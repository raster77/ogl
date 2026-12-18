#include "gl2d/Canvas.hpp"

#include "gl2d/BlendMode.hpp"
#include "gl2d/PrimitiveArray.hpp"
#include "gl2d/RenderWindow.hpp"
#include "gl2d/Shader.hpp"
#include "gl2d/Utf8.hpp"
#include "gl2d/Vertex.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>

namespace gl2d {

namespace {

/**
 * @brief Ceiling on the subdivisions per edge a gradient-filled/stroked triangle is cut into --
 * the resolution a single triangle (a plain `fillRect`, or a `fill()`/`stroke()` whose path is
 * just one triangle/quad) gets. See `gradientSubdivisionsFor` for how a shape already broken into
 * many base triangles or segments (an `arc`-approximated circle, a sampled curve) gets fewer
 * subdivisions per piece instead of this ceiling applied to each of them.
 */
constexpr uint32_t GRADIENT_MESH_RESOLUTION = 16;

/**
 * @brief Deepest `save()` nesting `Canvas` keeps; see `Canvas::save`.
 */
constexpr std::size_t MAX_STATE_STACK_DEPTH = 1024;

/** @brief Share of a ring's area its triangles may miss or exceed before ear clipping is retried. */
constexpr double AREA_TOLERANCE_RELATIVE = 1e-3;

/** @brief Glyphs per translucent dilated text draw call; the size of the shader's `u_Bounds`. */
constexpr std::size_t TEXT_BATCH_GLYPHS = 32;

/** @brief Offset in texture coordinate between two glyphs of a batch, wider than any grown quad. */
constexpr float TEXT_SLOT = 16.0f;

/* Dilates a glyph by keeping the largest coverage among samples on a circle -- the same eight offsets
 * the opaque path draws as separate quads, but blended once. Empty fragments are discarded so they do
 * not claim a pixel in the single-coverage stencil. */
constexpr const char* DILATION_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec4 u_Bounds[32];
uniform vec2 u_Radius;
uniform float u_PremultiplyTexels;

void main()
{
	int glyph = int(floor((v_TexCoord.x + 8.0) / 16.0));
	vec2 uv = v_TexCoord - vec2(16.0 * float(glyph), 0.0);
	vec4 bounds = u_Bounds[glyph];

	float coverage = 0.0;
	for (int i = 0; i < 8; ++i) {
		float angle = 6.28318530718 * float(i) / 8.0;
		vec2 at = uv - u_Radius * vec2(cos(angle), sin(angle));
		float alpha = texture(u_Texture, clamp(at, bounds.xy, bounds.zw)).a;
		bool inside = all(greaterThanEqual(at, bounds.xy)) && all(lessThanEqual(at, bounds.zw));
		coverage = max(coverage, inside ? alpha : 0.0);
	}

	if (coverage <= 0.0) {
		discard;
	}

	o_Color = v_Color * vec4(vec3(mix(1.0, coverage, u_PremultiplyTexels)), coverage);
}
)";

/**
 * @brief Chooses how finely one gradient-filled/stroked triangle is subdivided, scaled down from
 * `GRADIENT_MESH_RESOLUTION` by how many base triangles the shape it belongs to already has.
 *
 * Without this, a gradient applied to a finely-sampled path -- `arc`'s ~90-triangle fan for a full
 * circle, a `stroke()`'d curve's many short segments -- would re-tessellate *every one* of those
 * already-thin triangles at the full resolution, multiplying an already fine mesh by
 * `GRADIENT_MESH_RESOLUTION`² on top of what `buildArcPoints`/`bezierSegmentCount` already spent:
 * tens of thousands of vertices rebuilt on the CPU every single frame for one circle, a real
 * stutter rather than just a wasted draw call. Scaling by `1/sqrt(baseTriangleCount)` keeps the
 * total output triangle count roughly constant (about `2 * GRADIENT_MESH_RESOLUTION²`) regardless
 * of how many base triangles the shape has, while a shape that's already just one or two triangles
 * (the common case: a `fillRect`, a `fill()`'d convex path with few points) still gets the full
 * resolution, since it has no other triangles to lean on for the gradient's own smoothness.
 *
 * @param baseTriangleCount Number of triangles the shape has before any gradient subdivision -- a
 * `fill()`'s fan triangle count, or a `stroke()`'s segment count times 2.
 * @return Subdivisions per triangle edge, clamped to `[1, GRADIENT_MESH_RESOLUTION]`.
 */
uint32_t gradientSubdivisionsFor(std::size_t baseTriangleCount) {
	if (baseTriangleCount == 0) {
		return 1;
	}

	constexpr float REFERENCE_TRIANGLE_COUNT = 2.0f;
	float scaled = static_cast<float>(GRADIENT_MESH_RESOLUTION)
			* std::sqrt(REFERENCE_TRIANGLE_COUNT / static_cast<float>(baseTriangleCount));
	return std::clamp(static_cast<uint32_t>(scaled + 0.5f), 1u, GRADIENT_MESH_RESOLUTION);
}

/**
 * @brief Unit-length direction from `from` to `to`, or the zero vector if the two coincide.
 *
 * @param from Segment start.
 * @param to Segment end.
 * @return The segment's unit direction.
 */
Vec2 direction(const Vec2& from, const Vec2& to) {
	Vec2 delta = to - from;
	float length = distance(from, to);
	if (length == 0.0f) {
		return Vec2();
	}

	return Vec2(delta.x / length, delta.y / length);
}

/**
 * @brief Maps a `CompositeOperation` onto the `BlendMode` factor pair it's built on -- see
 * `Canvas`'s class documentation for why only these seven of the real API's ~26 named modes are
 * representable this way.
 *
 * Four of the seven only come out right on a source whose RGB has already been multiplied by its
 * own alpha; `expectsPremultipliedSource` names them, and `premultiplied`/`premultiplyVertices`
 * are what every draw path runs its colors through before submitting. See that function for why.
 *
 * `Multiply` does not reuse `BlendMode::MULTIPLY` (`src * dst`, destination factor `Zero`): that
 * preset drops the destination entirely, so a source that is only partly opaque still darkens at
 * full strength. The real API's `multiply` is `(1 - a) * dst + a * src * dst`, which is the
 * destination factor `OneMinusSrcAlpha` below, against a premultiplied source. Its alpha channel
 * needs its own factors -- a separable blend mode composites its *alpha* source-over, `a + ad *
 * (1 - a)`, which `DstColor` would not give -- hence the six-argument constructor there and the
 * two-argument one everywhere else, where the color factors already happen to produce it.
 *
 * @param op Composite operation to map.
 * @return The equivalent blend mode.
 */
BlendMode blendModeFor(CompositeOperation op) {
	/* Deliberately no default label: -Wswitch flags any CompositeOperation added later without an
	 * entry here, the same convention Buffer.cpp's shaderDataTypeInfo uses. */
	switch (op) {
	case CompositeOperation::SourceOver:
		return BlendMode::ALPHA;
	case CompositeOperation::DestinationOver:
		return BlendMode(BlendMode::Factor::OneMinusDstAlpha, BlendMode::Factor::One)
				.withPremultipliedTexels();
	case CompositeOperation::Lighter:
		return BlendMode::ADD;
	case CompositeOperation::Copy:
		return BlendMode::NONE;
	case CompositeOperation::Xor:
		return BlendMode(BlendMode::Factor::OneMinusDstAlpha, BlendMode::Factor::OneMinusSrcAlpha)
				.withPremultipliedTexels();
	case CompositeOperation::Multiply:
		return BlendMode(BlendMode::Factor::DstColor, BlendMode::Factor::OneMinusSrcAlpha,
				BlendMode::Equation::Add, BlendMode::Factor::One,
				BlendMode::Factor::OneMinusSrcAlpha, BlendMode::Equation::Add)
				.withPremultipliedTexels();
	case CompositeOperation::Screen:
		return BlendMode(BlendMode::Factor::OneMinusDstColor, BlendMode::Factor::One)
				.withPremultipliedTexels();
	}

	return BlendMode::ALPHA;
}

/**
 * @brief Tells whether a composite operation's blend factors expect a source whose RGB has already
 * been multiplied by its own alpha.
 *
 * The engine's pipeline is straight-alpha end to end (`RenderWindow`'s `writeVertexColor` copies
 * `r`/`g`/`b`/`a` through untouched, and no shader premultiplies), which `SourceOver` and `Lighter`
 * are fine with: their `SrcAlpha` source factor applies the alpha in the blender itself. The other
 * four have no `SrcAlpha` factor to spare -- it is already spent on `OneMinusDstAlpha`,
 * `OneMinusDstColor` or `DstColor` -- so the alpha has to be folded into the color *before* the
 * blender sees it, or it is simply dropped: without this, `setGlobalAlpha(0)` followed by a
 * `Multiply`/`Screen`/`DestinationOver` draw still paints at full strength.
 *
 * `Copy` is left out on purpose. It overwrites the destination outright, which is exactly what the
 * real API's `"copy"` does with a partly transparent source too, so there is nothing to fold in.
 *
 * @param op Composite operation to test.
 * @return `true` if colors drawn under `op` must go through `premultiplied` first.
 */
bool expectsPremultipliedSource(CompositeOperation op) {
	/* Deliberately no default label -- see blendModeFor. */
	switch (op) {
	case CompositeOperation::SourceOver:
	case CompositeOperation::Lighter:
	case CompositeOperation::Copy:
		return false;
	case CompositeOperation::DestinationOver:
	case CompositeOperation::Xor:
	case CompositeOperation::Multiply:
	case CompositeOperation::Screen:
		return true;
	}

	return false;
}

/**
 * @brief Multiplies a color's RGB by its own alpha, leaving the alpha channel alone.
 *
 * @param color Color to premultiply.
 * @return The premultiplied color; unchanged for a fully opaque one.
 */
Color premultiplied(const Color& color) {
	float alpha = static_cast<float>(color.a) / 255.0f;
	return Color(static_cast<uint8_t>(static_cast<float>(color.r) * alpha),
			static_cast<uint8_t>(static_cast<float>(color.g) * alpha),
			static_cast<uint8_t>(static_cast<float>(color.b) * alpha), color.a);
}

/**
 * @brief Premultiplies a whole vertex run in place, the counterpart of `premultiplied` for the
 * paths that build geometry rather than hand `RenderWindow` a single fill color.
 *
 * Run over the *assembled* vertices rather than at each color's construction, which is what makes
 * the antialiasing feather come out right for free: its outer edge is written as the boundary color
 * with a zero alpha (`appendFeatherQuad`), and premultiplying that gives `(0, 0, 0, 0)` -- the only
 * spelling of "transparent" the GPU can interpolate towards correctly once the rest of the run is
 * premultiplied. Feathering to `(r, g, b, 0)` instead would have the interpolated midpoint carry
 * full-strength color at half alpha, which under `Screen` or `Multiply` is a visible band.
 *
 * @param vertices Vertices to premultiply, modified in place.
 */
void premultiplyVertices(std::vector<Vertex>& vertices) {
	for (Vertex& vertex : vertices) {
		vertex.color = premultiplied(vertex.color);
	}
}

/**
 * @brief Reorders a triangle list so every triangle with a fully transparent vertex -- an
 * antialiasing feather band, whose outer edge fades to alpha 0 -- comes after the solid ones, keeping
 * the original order within each group.
 *
 * For `RenderWindow::drawTrianglesSingleCoverage`, where the first triangle over a pixel wins it: a
 * solid piece must win over the soft edge of its neighbour, or the neighbour's half-faded feather
 * would stand in for it at every joint.
 *
 * A gradient stroke with an alpha-0 stop can also produce such a vertex; its triangle is then
 * ordered with the feathers, which at worst lets a neighbouring solid piece win over it at a joint.
 *
 * @param vertices Triangle-list vertices (a multiple of 3), reordered in place.
 */
void solidTrianglesFirst(std::vector<Vertex>& vertices) {
	auto isFeather = [](const Vertex* triangle) {
		return triangle[0].color.a == 0 || triangle[1].color.a == 0 || triangle[2].color.a == 0;
	};

	std::vector<Vertex> feather;
	std::size_t solidEnd = 0;
	for (std::size_t i = 0; i + 2 < vertices.size(); i += 3) {
		if (isFeather(&vertices[i])) {
			feather.insert(feather.end(), vertices.begin() + static_cast<std::ptrdiff_t>(i),
					vertices.begin() + static_cast<std::ptrdiff_t>(i + 3));
		} else {
			if (solidEnd != i) {
				std::copy(vertices.begin() + static_cast<std::ptrdiff_t>(i),
						vertices.begin() + static_cast<std::ptrdiff_t>(i + 3),
						vertices.begin() + static_cast<std::ptrdiff_t>(solidEnd));
			}
			solidEnd += 3;
		}
	}

	std::copy(feather.begin(), feather.end(), vertices.begin() + static_cast<std::ptrdiff_t>(solidEnd));
}

/**
 * @brief X offset from a `TextAlign` anchor to the string's left edge -- what `fillText` adds to
 * its caller-given `x` before laying glyphs out left-to-right as it always has.
 *
 * @param align Current text alignment.
 * @param width String's advance width, from `Canvas::measureText`; ignored for `TextAlign::Left`.
 * @return The offset, always `<= 0` since every alignment anchors at or right of the left edge.
 */
float textAlignOffset(TextAlign align, float width) {
	/* Deliberately no default label -- see blendModeFor. */
	switch (align) {
	case TextAlign::Left:
		return 0.0f;
	case TextAlign::Center:
		return -width * 0.5f;
	case TextAlign::Right:
		return -width;
	}

	return 0.0f;
}

/**
 * @brief Y offset from a `TextBaseline` anchor to the alphabetic baseline -- what `fillText` adds
 * to its caller-given `y` before laying glyphs out relative to the baseline as it always has.
 *
 * @param baseline Current text baseline.
 * @param font Font metrics are read from; ignored for `TextBaseline::Alphabetic`.
 * @param scale Scale from the font's baked pixel height to the current character size, the same
 * factor every other font metric in this file is multiplied by.
 * @return The offset, in local units.
 */
float textBaselineOffset(TextBaseline baseline, const Font& font, float scale) {
	/* Deliberately no default label -- see blendModeFor. */
	switch (baseline) {
	case TextBaseline::Alphabetic:
		return 0.0f;
	case TextBaseline::Top:
		return font.getAscent() * scale;
	case TextBaseline::Middle:
		return (font.getAscent() + font.getDescent()) * 0.5f * scale;
	case TextBaseline::Bottom:
		return font.getDescent() * scale;
	}

	return 0.0f;
}

/**
 * @brief Width, in screen pixels, that fill/stroke boundaries are feathered by for
 * antialiasing -- enough to cover one pixel of coverage falloff without visibly softening the
 * shape.
 */
constexpr float ANTIALIAS_FEATHER_PIXELS = 1.0f;

/**
 * @brief Directions `Canvas::strokeText` redraws each glyph's coverage quad at, around a circle of
 * radius `lineWidth / 2`, to approximate an outline by dilation -- see the class documentation's
 * note on `strokeText`. Also the sample count `Canvas::fillText`/`strokeText`'s shadow pass dilates
 * its own glyph quads at, approximating a shadow's blur the same way (see the class documentation's
 * note on shadows) -- one shared constant since both are "how round does the dilated silhouette
 * need to look" the same question. 8 (the N/S/E/W/NE/NW/SE/SW compass directions) is the usual
 * count this offset-blit technique uses elsewhere -- round enough that the dilated silhouette
 * doesn't read as octagonal at the character sizes/line widths a UI actually uses, without costing
 * a draw call per glyph per degree of a finer sweep the way `appendRoundJoin`/`appendRoundCap`'s
 * 10-degree fans do for stroked geometry (those build cheap triangles; each direction here is a
 * full textured `RenderWindow::drawQuad`).
 */
constexpr uint32_t STROKE_TEXT_SAMPLES = 8;

/**
 * @brief Converts a pixel-space width into the caller's local coordinate system, from a
 * transform's average 2D scale -- the shared conversion both the fixed antialiasing feather
 * (`antialiasFeatherWidth`) and a shadow's `shadowBlur` (`Canvas::shadowFeatherWidth`) go through.
 *
 * `Canvas`'s transform doesn't carry the active `View`, so this is an approximation good enough
 * for the common case of the default, 1:1-pixel view, the same simplification the gradient mesh
 * subdivision elsewhere in this file makes.
 *
 * @param transform Transform the feathered geometry will be drawn through.
 * @param pixels Width in device pixels to convert.
 * @return Width in local units; `0` for a degenerate (near-zero scale) transform, which callers
 * treat as "skip feathering" rather than dividing by near-zero.
 */
float pixelWidthToLocalUnits(const Mat4& transform, float pixels) {
	const float* m = transform.getData();
	float scaleX = std::sqrt(m[0] * m[0] + m[1] * m[1]);
	float scaleY = std::sqrt(m[4] * m[4] + m[5] * m[5]);
	float scale = (scaleX + scaleY) * 0.5f;
	if (scale < 1e-6f) {
		return 0.0f;
	}

	return pixels / scale;
}

/**
 * @brief Converts the fixed pixel-space antialiasing feather width into the caller's local
 * coordinate system.
 *
 * Every fill/stroke boundary is feathered by extruding it outward by this many local units and
 * fading the extruded edge's alpha to zero, so the softened band measures about one device pixel
 * wide on screen regardless of how the current transform has scaled the shape.
 *
 * @param transform Transform the feathered geometry will be drawn through.
 * @return Feather width in local units; see `pixelWidthToLocalUnits`.
 */
float antialiasFeatherWidth(const Mat4& transform) {
	return pixelWidthToLocalUnits(transform, ANTIALIAS_FEATHER_PIXELS);
}

/**
 * @brief Intersects two axis-aligned pixel rectangles, in the style of `Canvas::clip`'s "clipping
 * region only ever shrinks" rule.
 *
 * @param a First rectangle.
 * @param b Second rectangle.
 * @return Their overlap; a zero-size rectangle (at an unspecified position) if they don't overlap
 * at all, matching `IntRect`'s own "empty rect at the origin" default for the same "nothing here"
 * meaning.
 */
IntRect intersectRects(const IntRect& a, const IntRect& b) {
	int32_t left = std::max(a.left, b.left);
	int32_t top = std::max(a.top, b.top);
	int32_t right = std::min(a.left + a.width, b.left + b.width);
	int32_t bottom = std::min(a.top + a.height, b.top + b.height);

	if (right <= left || bottom <= top) {
		return IntRect();
	}

	return IntRect(left, top, right - left, bottom - top);
}

/**
 * @brief Samples a flat color or a gradient at a point, the same per-vertex choice
 * `appendStrokeTriangle`/`appendGradientTriangle` make, but as a plain color rather than a
 * `Vertex` -- what an antialiasing feather triangle needs to pick a starting color for its fade
 * to transparent.
 *
 * @param point Point to sample, local space; ignored when `gradient` is empty.
 * @param color Color to return when `gradient` is empty; expected to already carry
 * `globalAlpha` (see `Canvas::withAlpha`), matching every flat-color path in this file.
 * @param gradient Gradient to sample instead of `color`, or an empty pointer for a flat color.
 * @param globalAlpha Opacity the gradient-sampled color's alpha is scaled by; ignored when
 * `gradient` is empty.
 * @return The color to feather from at `point`.
 */
Color sampleColorAt(const Vec2& point, const Color& color, const CanvasGradient* gradient,
		float globalAlpha) {
	if (!gradient) {
		return color;
	}

	Color sampled = gradient->sample(point);
	return Color(sampled.r, sampled.g, sampled.b,
			static_cast<uint8_t>(static_cast<float>(sampled.a) * globalAlpha));
}

/**
 * @brief Appends one antialiasing feather quad: a thin strip along a boundary edge, opaque at
 * the edge itself and fading to fully transparent along its extruded outer edge.
 *
 * The shared building block every antialiased boundary in this file -- a fill's silhouette, a
 * stroke segment's two long edges, a join's outer or inner corner -- goes through, so the fade
 * is built the same way everywhere.
 *
 * @param inner0 First boundary point, drawn opaque.
 * @param inner1 Second boundary point, drawn opaque.
 * @param outer0 `inner0` extruded away from the shape by the feather width.
 * @param outer1 `inner1` extruded away from the shape by the feather width.
 * @param color0 Color at `inner0`; `outer0` gets the same color with zero alpha.
 * @param color1 Color at `inner1`; `outer1` gets the same color with zero alpha.
 * @param out Destination vector the two triangles are appended to.
 */
void appendFeatherQuad(const Vec2& inner0, const Vec2& inner1, const Vec2& outer0,
		const Vec2& outer1, const Color& color0, const Color& color1, std::vector<Vertex>& out) {
	Color transparent0(color0.r, color0.g, color0.b, 0);
	Color transparent1(color1.r, color1.g, color1.b, 0);

	out.emplace_back(inner0, color0);
	out.emplace_back(inner1, color1);
	out.emplace_back(outer1, transparent1);

	out.emplace_back(inner0, color0);
	out.emplace_back(outer1, transparent1);
	out.emplace_back(outer0, transparent0);
}

float signedTriangleArea2(const Vec2& a, const Vec2& b, const Vec2& c);

/**
 * @brief Signed area of a closed polygon via the shoelace formula, twice the true area with sign
 * encoding winding direction -- used to compare two subpaths' relative winding
 * (`classifySubpathsForFill`'s nonzero rule), to force a consistent orientation before
 * triangulating (`buildRing`), and to pick each edge's outward side in
 * `appendPolygonAntialiasing`, never as an actual area measurement.
 *
 * @param points Polygon points, treated as closed regardless of the source subpath's own `closed`
 * flag, matching `fill()`.
 * @return Twice the signed area; `0` for fewer than 3 points.
 */
float polygonSignedArea(const std::vector<Vec2>& points) {
	float area = 0.0f;
	/* Summed relative to the first point: on absolute coordinates far from the origin, the products round
	 * by more than a small polygon's area and the sign comes out random. */
	for (std::size_t i = 1; i + 1 < points.size(); ++i) {
		area += signedTriangleArea2(points[0], points[i], points[i + 1]);
	}
	return area;
}

/**
 * @brief Feathers a simple polygon's boundary for antialiasing.
 *
 * Each edge gets one `appendFeatherQuad`, extruded away from the polygon's interior (or, for a
 * hole, into it -- see `extrudeInward`). Which side that is comes from the polygon's own **winding
 * direction**, not from where its centroid falls: for a contour wound so that `polygonSignedArea`
 * is positive, the interior lies to the left of every directed edge, so the outward normal of the
 * edge `p0 -> p1` is `(dir.y, -dir.x)`, and the mirror of that for a negative area. The relation is
 * purely algebraic -- the shoelace sign and the "left" side flip together -- so it holds whichever
 * way the coordinate system's Y axis points, and it is exact for *any* simple contour, concave
 * included.
 *
 * That matters because a centroid-based test (the obvious alternative: extrude away from the
 * average of the points) is wrong exactly where `fill()` needs it most. The arithmetic centroid of
 * a U, a C or a tightly-closed L falls *inside the notch*, which is outside the polygon, so every
 * edge bordering that notch gets an inverted normal: instead of softening the boundary, the feather
 * lands on top of the fill as a translucent band, eroding the edge rather than smoothing it. The
 * winding test costs one extra pass over the points -- less than the centroid it replaces, which
 * needed one pass plus a dot product per edge.
 *
 * @param points Polygon points, in order, treated as closed regardless of the source subpath's
 * own `closed` flag -- matching `fill()` always treating every subpath as closed.
 * @param color Color written to the boundary when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample the boundary from instead of `color`, or an empty pointer.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat fill.
 * @param featherWidth Feather width in local units, from `antialiasFeatherWidth`; `0` (or fewer
 * than 3 points) skips antialiasing entirely.
 * @param extrudeInward `true` to extrude the feather into the polygon's own interior instead of
 * away from it -- for a subpath `fill()`'s classification found to be a hole, whose filled triangles
 * lie outside its boundary rather than inside, so the transparent side of its feather is the
 * interior. Reads off the same winding, so it is correct for a hole wound either way, which
 * `FillRule::EvenOdd` allows.
 * @param out Destination vector the feather triangles are appended to.
 */
void appendPolygonAntialiasing(const std::vector<Vec2>& points, const Color& color,
		const CanvasGradient* gradient, float globalAlpha, float featherWidth, bool extrudeInward,
		std::vector<Vertex>& out) {
	if (points.size() < 3 || featherWidth <= 0.0f) {
		return;
	}

	/* A zero signed area means a fully degenerate contour (every point collinear, or the polygon
	 * folded exactly onto itself): it encloses nothing, so there is no "outward" to feather towards
	 * and nothing on screen to soften. */
	float area = polygonSignedArea(points);
	if (area == 0.0f) {
		return;
	}

	bool outwardIsRightOfEdge = (area > 0.0f) != extrudeInward;

	for (std::size_t i = 0; i < points.size(); ++i) {
		const Vec2& p0 = points[i];
		const Vec2& p1 = points[(i + 1) % points.size()];

		Vec2 edgeDir = direction(p0, p1);
		if (edgeDir.x == 0.0f && edgeDir.y == 0.0f) {
			continue;
		}

		Vec2 normal = outwardIsRightOfEdge ? Vec2(edgeDir.y, -edgeDir.x)
				: Vec2(-edgeDir.y, edgeDir.x);

		Vec2 offset = normal * featherWidth;
		appendFeatherQuad(p0, p1, p0 + offset, p1 + offset,
				sampleColorAt(p0, color, gradient, globalAlpha),
				sampleColorAt(p1, color, gradient, globalAlpha), out);
	}
}

/**
 * @brief Subdivides a triangle into a uniform barycentric grid and samples a gradient at each
 * resulting vertex, so the GPU's per-vertex color interpolation approximates the gradient across
 * the whole triangle instead of just its 3 corners. See `CanvasGradient`'s class documentation for
 * why this is only an approximation, and `GRADIENT_MESH_RESOLUTION` for the fixed subdivision this
 * file uses.
 *
 * @param p0 First corner, local space.
 * @param p1 Second corner.
 * @param p2 Third corner.
 * @param gradient Gradient to sample.
 * @param globalAlpha Opacity every sampled color is scaled by.
 * @param subdivisions Subdivisions per edge, from `gradientSubdivisionsFor`; 1 leaves the triangle
 * whole (just its 3 corners sampled).
 * @param out Destination vector the resulting triangle list is appended to.
 */
void appendGradientTriangle(const Vec2& p0, const Vec2& p1, const Vec2& p2,
		const CanvasGradient& gradient, float globalAlpha, uint32_t subdivisions,
		std::vector<Vertex>& out) {
	auto sampleVertex = [&](const Vec2& point) {
		Color color = gradient.sample(point);
		return Vertex(point, Color(color.r, color.g, color.b,
				static_cast<uint8_t>(static_cast<float>(color.a) * globalAlpha)));
	};

	/* Point (i, j) of the triangle's grid: row i (0..subdivisions) holds i+1 points interpolated
	 * between the p0->p1 edge and the p0->p2 edge, both at parameter i/subdivisions -- the standard
	 * "triangle grid" tessellation, with row 0 collapsed to p0 and row `subdivisions` running along
	 * the p1->p2 edge. Computed on demand rather than materialized into a vector of rows: this runs
	 * once per triangle of every gradient-filled shape, every frame, and holding the grid cost one
	 * heap allocation per row (up to 18 per triangle) to save the handful of multiply-adds below --
	 * themselves far cheaper than the gradient sample each point is about to feed. */
	auto gridPoint = [&](uint32_t i, uint32_t j) {
		float u = static_cast<float>(i) / static_cast<float>(subdivisions);
		Vec2 left = p0 + (p1 - p0) * u;
		Vec2 right = p0 + (p2 - p0) * u;
		float v = i == 0 ? 0.0f : static_cast<float>(j) / static_cast<float>(i);
		return left + (right - left) * v;
	};

	out.reserve(out.size() + subdivisions * subdivisions * 3);
	for (uint32_t i = 1; i <= subdivisions; ++i) {
		for (uint32_t j = 0; j < i; ++j) {
			out.push_back(sampleVertex(gridPoint(i - 1, j)));
			out.push_back(sampleVertex(gridPoint(i, j)));
			out.push_back(sampleVertex(gridPoint(i, j + 1)));

			if (j + 1 < i) {
				out.push_back(sampleVertex(gridPoint(i - 1, j)));
				out.push_back(sampleVertex(gridPoint(i, j + 1)));
				out.push_back(sampleVertex(gridPoint(i - 1, j + 1)));
			}
		}
	}
}

/**
 * @brief Appends one triangle to a stroke's vertex list, flat-colored or gradient-sampled.
 *
 * The shared building block every stroke triangle -- a segment quad's two halves, and a join's
 * bevel/miter/round-fan triangles -- goes through, so all of them sample a gradient the same way.
 *
 * @param a First corner.
 * @param b Second corner.
 * @param c Third corner.
 * @param color Color written to every vertex when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample each vertex from instead of `color`, or an empty pointer for a
 * flat stroke.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat stroke.
 * @param subdivisions Gradient mesh subdivisions for this triangle; ignored for a flat stroke.
 * @param out Destination vector the triangle is appended to.
 */
void appendStrokeTriangle(const Vec2& a, const Vec2& b, const Vec2& c, const Color& color,
		const CanvasGradient* gradient, float globalAlpha, uint32_t subdivisions,
		std::vector<Vertex>& out) {
	if (gradient) {
		appendGradientTriangle(a, b, c, *gradient, globalAlpha, subdivisions, out);
	} else {
		out.emplace_back(a, color);
		out.emplace_back(b, color);
		out.emplace_back(c, color);
	}
}

/**
 * @brief Appends a round join's arc-fan triangles, filling a stroke's outer corner between the two
 * edge points a joint's neighboring segments contribute there.
 *
 * @param joint Point shared by the two segments meeting at this corner -- the fan's apex.
 * @param from Arc start point, `halfWidth` from `joint` -- the incoming segment's outer edge point.
 * @param to Arc end point, `halfWidth` from `joint` -- the outgoing segment's outer edge point.
 * @param halfWidth Arc radius, half the stroke's line width.
 * @param color Color written to every vertex when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample each fan triangle's vertices from instead of `color`, or an
 * empty pointer for a flat stroke.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat stroke.
 * @param subdivisions Gradient mesh subdivisions per fan triangle; ignored for a flat stroke.
 * @param featherWidth Antialiasing feather width, in local units, feathering the fan's outer
 * arc; `0` skips it. See `antialiasFeatherWidth`.
 * @param out Destination vector the triangles are appended to.
 */
void appendRoundJoin(const Vec2& joint, const Vec2& from, const Vec2& to, float halfWidth,
		const Color& color, const CanvasGradient* gradient, float globalAlpha,
		uint32_t subdivisions, float featherWidth, std::vector<Vertex>& out) {
	float angleFrom = std::atan2(from.y - joint.y, from.x - joint.x);
	float angleTo = std::atan2(to.y - joint.y, to.x - joint.x);

	/* Sweep the short way around the joint -- the same corner a miter/bevel join would close --
	 * rather than the long way around the circle. */
	float delta = angleTo - angleFrom;
	while (delta > PI) {
		delta -= 2.0f * PI;
	}
	while (delta <= -PI) {
		delta += 2.0f * PI;
	}

	/* One fan triangle per 10 degrees of sweep -- coarser than arc()'s 4-degree full-circle
	 * sampling, since a join's sweep is at most a half turn and usually much less. */
	uint32_t segments = std::clamp(
			static_cast<uint32_t>(std::abs(delta) / toRadians(10.0f)) + 1, 1u, 18u);

	Vec2 previous = from;
	for (uint32_t i = 1; i <= segments; ++i) {
		Vec2 point;
		if (i == segments) {
			point = to;
		} else {
			float angle = angleFrom + delta * (static_cast<float>(i) / static_cast<float>(segments));
			point = joint + Vec2(halfWidth * std::cos(angle), halfWidth * std::sin(angle));
		}

		appendStrokeTriangle(joint, previous, point, color, gradient, globalAlpha, subdivisions, out);

		if (featherWidth > 0.0f) {
			Vec2 offsetPrevious = direction(joint, previous) * featherWidth;
			Vec2 offsetPoint = direction(joint, point) * featherWidth;
			appendFeatherQuad(previous, point, previous + offsetPrevious, point + offsetPoint,
					sampleColorAt(previous, color, gradient, globalAlpha),
					sampleColorAt(point, color, gradient, globalAlpha), out);
		}

		previous = point;
	}
}

/**
 * @brief Appends a round line cap's arc-fan triangles: a half-circle bulging outward from an open
 * subpath's endpoint, the `LineCap::Round` counterpart to the square extension `LineCap::Square`
 * applies before the segment quad is even built and the flat edge `LineCap::Butt` leaves as-is.
 *
 * @param center Endpoint the cap is centered on.
 * @param outwardDir Unit direction the cap bulges away from the stroke -- the end segment's own
 * direction for the end cap, or its negation for the start cap.
 * @param halfWidth Cap radius, half the stroke's line width.
 * @param color Color written to every vertex when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample each fan triangle's vertices from instead of `color`, or an
 * empty pointer for a flat stroke.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat stroke.
 * @param subdivisions Gradient mesh subdivisions per fan triangle; ignored for a flat stroke.
 * @param featherWidth Antialiasing feather width, in local units, feathering the cap's outer arc;
 * `0` skips it. See `antialiasFeatherWidth`.
 * @param out Destination vector the triangles are appended to.
 */
void appendRoundCap(const Vec2& center, const Vec2& outwardDir, float halfWidth, const Color& color,
		const CanvasGradient* gradient, float globalAlpha, uint32_t subdivisions, float featherWidth,
		std::vector<Vertex>& out) {
	Vec2 normal(-outwardDir.y, outwardDir.x);
	float startAngle = std::atan2(normal.y, normal.x);

	/* Sweeps a half turn from +normal, through outwardDir, to -normal -- the same 10-degree fan
	 * density appendRoundJoin uses. */
	uint32_t segments = std::clamp(static_cast<uint32_t>(PI / toRadians(10.0f)) + 1, 1u, 18u);

	Vec2 previous = center + normal * halfWidth;
	for (uint32_t i = 1; i <= segments; ++i) {
		Vec2 point;
		if (i == segments) {
			point = center - normal * halfWidth;
		} else {
			float angle = startAngle - PI * (static_cast<float>(i) / static_cast<float>(segments));
			point = center + Vec2(halfWidth * std::cos(angle), halfWidth * std::sin(angle));
		}

		appendStrokeTriangle(center, previous, point, color, gradient, globalAlpha, subdivisions, out);

		if (featherWidth > 0.0f) {
			Vec2 offsetPrevious = direction(center, previous) * featherWidth;
			Vec2 offsetPoint = direction(center, point) * featherWidth;
			appendFeatherQuad(previous, point, previous + offsetPrevious, point + offsetPoint,
					sampleColorAt(previous, color, gradient, globalAlpha),
					sampleColorAt(point, color, gradient, globalAlpha), out);
		}

		previous = point;
	}
}

/**
 * @brief One polyline segment's endpoints, unit direction and unit left-side normal -- the shared
 * geometry `buildStrokeVertices` needs both for the segment's own quad and for the join it forms
 * with its neighbor.
 */
struct StrokeSegment {
	Vec2 p0;
	Vec2 p1;
	Vec2 dir;
	Vec2 unitNormal;
};

/**
 * @brief Builds direction/normal data for every segment of a subpath, in path order -- including
 * the closing segment back to the first point for a closed subpath -- merging away any segment too
 * short to have a meaningful direction, so a joint's two neighbors always have well-defined ones.
 *
 * @param points Subpath points; fewer than 2 leaves nothing to segment.
 * @param closed `true` to also build the closing segment from the last point back to the first.
 * @param halfWidth Half the line width; a segment under a thousandth of it is invisible.
 * @return The subpath's non-degenerate segments, in path order; none for fewer than 2 points.
 */
std::vector<StrokeSegment> buildStrokeSegments(const std::vector<Vec2>& points, bool closed,
		float halfWidth) {
	std::vector<StrokeSegment> segments;

	/* States the "at least 2 points" contract as much as it guards the subtraction below: on an
	 * empty vector `points.size() - 1` wraps to SIZE_MAX, and the reserve throws std::length_error
	 * before the loop can even run. `buildDashedPolylines` guards the same expression the same way,
	 * and every current caller already filters shorter subpaths out -- this is what keeps that from
	 * being load-bearing. */
	if (points.size() < 2) {
		return segments;
	}

	std::size_t segmentCount = points.size() - 1 + (closed ? 1 : 0);
	segments.reserve(segmentCount);
	Vec2 p0 = points[0];
	for (std::size_t i = 0; i < segmentCount; ++i) {
		const Vec2& p1 = points[(i + 1) % points.size()];

		/* The second term covers rounding far from the origin: sin(2 PI) alone leaves a full circle's
		 * last point a few ulps off its first. A skipped point leaves p0 in place, so a run of short
		 * steps still adds up to a segment. */
		float tolerance = std::max(halfWidth * 1e-3f, std::max(std::fabs(p1.x), std::fabs(p1.y)) * 4e-7f);
		Vec2 dir = direction(p0, p1);
		if ((dir.x == 0.0f && dir.y == 0.0f) || distance(p0, p1) <= tolerance) {
			continue;
		}

		segments.push_back(StrokeSegment{ p0, p1, dir, Vec2(-dir.y, dir.x) });
		p0 = p1;
	}

	return segments;
}

/**
 * @brief Builds a triangle list stroking a polyline: one quad per segment (extended past an open
 * endpoint only for `LineCap::Square`), plus join geometry filling the gap/overlap each interior
 * joint would otherwise leave, plus a `LineCap::Round` endpoint's arc fan.
 *
 * An open subpath's two endpoints are finished per `lineCap`: `Square` extends the segment quad by
 * `halfWidth` past the endpoint before it's even built (the same shortcut every open endpoint took
 * before this property existed), `Round` leaves the quad unextended and appends a half-circle fan
 * there instead (via `appendRoundCap`), and `Butt` leaves the quad unextended with no fan -- a flat
 * edge exactly at the endpoint. Every other shared point between two segments is a joint: its
 * *inner* (concave) side is always
 * closed with a plain triangle (a miter/round join there would sit almost on the joint itself), and
 * its *outer* (convex) side follows `lineJoin` -- `Bevel`'s flat triangle, `Round`'s arc fan (via
 * `appendRoundJoin`), or `Miter`'s point-extension, itself falling back to `Bevel` past
 * `miterLimit`. The miter point uses the same `(n0 + n1) / (1 + dot(n0, n1))` construction
 * `ConvexShape::buildOutlineVertices` uses for its ring -- see that function's documentation for the
 * derivation; a nearly-reversed pair of segments (`dot(n0, n1)` near -1) makes this blow up, which
 * is exactly the sharp-corner case `miterLimit` exists to catch.
 *
 * @param points Path points, in order; must hold at least 2.
 * @param closed `true` to also stroke the segment from the last point back to the first, and to
 * treat every point (including the wraparound) as a joint rather than an endpoint.
 * @param halfWidth Half the stroke's line width.
 * @param lineJoin How each joint's outer corner is filled.
 * @param lineCap How each open endpoint is finished; ignored (there being none) when `closed`.
 * @param miterLimit Ratio (of the miter's point-to-joint distance to the line width) past which a
 * `LineJoin::Miter` joint falls back to `LineJoin::Bevel`.
 * @param color Color written to every vertex when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample each triangle's vertices from instead of `color`, or an empty
 * pointer for a flat stroke.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat stroke,
 * since `color` is expected to already carry it (see `Canvas::withAlpha`).
 * @param featherWidth Antialiasing feather width, in local units, feathering every boundary edge
 * this function builds -- each segment's two long edges, its capped ends (if any), and every
 * joint's inner and outer corners. `0` skips it. See `antialiasFeatherWidth`.
 * @param out Destination vector the resulting triangle list is appended to -- appended, like every
 * other `append*` helper in this file, so a caller stroking a subpath per dash run fills one
 * vector instead of building and splicing a fresh one per run. A subpath with no non-degenerate
 * segment appends nothing.
 * @param wholePathSegmentCount Segment count of the *whole* subpath `points` was cut from, or `0`
 * if `points` is the whole subpath. A dash run is a handful of segments (often one), so sizing its
 * gradient subdivision from its own count would give every dash the maximum resolution -- hundreds
 * of dashes times hundreds of triangles, rebuilt every frame. The count of the whole path is what
 * `gradientSubdivisionsFor` should see.
 */
void buildStrokeVertices(const std::vector<Vec2>& points, bool closed, float halfWidth,
		LineJoin lineJoin, LineCap lineCap, float miterLimit, const Color& color,
		const CanvasGradient* gradient, float globalAlpha, float featherWidth,
		std::vector<Vertex>& out, std::size_t wholePathSegmentCount = 0) {
	std::vector<StrokeSegment> segments = buildStrokeSegments(points, closed, halfWidth);
	if (segments.empty()) {
		return;
	}

	/* Segment quads (2 triangles each) plus up to 2 more per interior joint for a miter -- a rough
	 * upper bound, good enough as gradientSubdivisionsFor's input; see its documentation. */
	uint32_t subdivisions = gradient ? gradientSubdivisionsFor(
			std::max(segments.size(), wholePathSegmentCount) * 4) : 0;
	if (!gradient) {
		out.reserve(out.size() + segments.size() * 6);
	}

	/* An open subpath caps its two loose ends with a square extension instead of a joint; a closed
	 * one has none -- every point is a joint, including the wraparound the loop below reaches via
	 * modulo. Applied to the StrokeSegment copies (not the underlying points) before the quads are
	 * built, so the extension only touches each end's own quad -- the joint loop below still reads
	 * each segment's original, un-extended p0/p1 as the joint location. */
	bool squareCapped = !closed && lineCap == LineCap::Square;
	Vec2 startExtension = squareCapped ? segments.front().dir * halfWidth : Vec2();
	Vec2 endExtension = squareCapped ? segments.back().dir * halfWidth : Vec2();

	for (std::size_t i = 0; i < segments.size(); ++i) {
		const StrokeSegment& segment = segments[i];
		Vec2 normal = segment.unitNormal * halfWidth;

		Vec2 p0 = (!closed && i == 0) ? segment.p0 - startExtension : segment.p0;
		Vec2 p1 = (!closed && i + 1 == segments.size()) ? segment.p1 + endExtension : segment.p1;

		Vec2 corner0 = p0 + normal;
		Vec2 corner1 = p1 + normal;
		Vec2 corner2 = p1 - normal;
		Vec2 corner3 = p0 - normal;

		appendStrokeTriangle(corner0, corner1, corner2, color, gradient, globalAlpha, subdivisions,
				out);
		appendStrokeTriangle(corner0, corner2, corner3, color, gradient, globalAlpha, subdivisions,
				out);

		if (featherWidth > 0.0f) {
			Vec2 outward = segment.unitNormal * featherWidth;
			appendFeatherQuad(corner0, corner1, corner0 + outward, corner1 + outward,
					sampleColorAt(corner0, color, gradient, globalAlpha),
					sampleColorAt(corner1, color, gradient, globalAlpha), out);
			appendFeatherQuad(corner3, corner2, corner3 - outward, corner2 - outward,
					sampleColorAt(corner3, color, gradient, globalAlpha),
					sampleColorAt(corner2, color, gradient, globalAlpha), out);

			/* An open endpoint's flat perpendicular edge -- present for both Butt and Square, just
			 * at a different distance past the joint -- is also a silhouette boundary needing a
			 * feather, extruded further along the segment's own direction rather than its normal.
			 * A Round endpoint instead gets its arc's own feather, from appendRoundCap below. */
			if (!closed && lineCap != LineCap::Round && i == 0) {
				Vec2 capOutward = segment.dir * -featherWidth;
				appendFeatherQuad(corner3, corner0, corner3 + capOutward, corner0 + capOutward,
						sampleColorAt(corner3, color, gradient, globalAlpha),
						sampleColorAt(corner0, color, gradient, globalAlpha), out);
			}
			if (!closed && lineCap != LineCap::Round && i + 1 == segments.size()) {
				Vec2 capOutward = segment.dir * featherWidth;
				appendFeatherQuad(corner1, corner2, corner1 + capOutward, corner2 + capOutward,
						sampleColorAt(corner1, color, gradient, globalAlpha),
						sampleColorAt(corner2, color, gradient, globalAlpha), out);
			}
		}
	}

	if (!closed && lineCap == LineCap::Round) {
		appendRoundCap(segments.front().p0, segments.front().dir * -1.0f, halfWidth, color, gradient,
				globalAlpha, subdivisions, featherWidth, out);
		appendRoundCap(segments.back().p1, segments.back().dir, halfWidth, color, gradient,
				globalAlpha, subdivisions, featherWidth, out);
	}

	std::size_t jointCount = closed ? segments.size() : (segments.size() - 1);
	for (std::size_t i = 0; i < jointCount; ++i) {
		const StrokeSegment& incoming = segments[i];
		const StrokeSegment& outgoing = segments[(i + 1) % segments.size()];

		Vec2 joint = incoming.p1;
		Vec2 n0 = incoming.unitNormal;
		Vec2 n1 = outgoing.unitNormal;

		float cross = incoming.dir.x * outgoing.dir.y - incoming.dir.y * outgoing.dir.x;
		float dot = n0.x * n1.x + n0.y * n1.y;

		/* Collinear (or reversing back on itself, which the segment quads already cover) --
		 * nothing to fill. */
		if (std::abs(cross) < 1e-6f) {
			continue;
		}

		/* The outer (convex) side of the turn is the one the path bends away from -- see the
		 * function documentation. */
		float sign = (cross > 0.0f) ? -1.0f : 1.0f;

		Vec2 outerA = joint + n0 * (sign * halfWidth);
		Vec2 outerB = joint + n1 * (sign * halfWidth);
		Vec2 innerA = joint - n0 * (sign * halfWidth);
		Vec2 innerB = joint - n1 * (sign * halfWidth);

		appendStrokeTriangle(joint, innerA, innerB, color, gradient, globalAlpha, subdivisions,
				out);
		if (featherWidth > 0.0f) {
			Vec2 offsetInnerA = direction(joint, innerA) * featherWidth;
			Vec2 offsetInnerB = direction(joint, innerB) * featherWidth;
			appendFeatherQuad(innerA, innerB, innerA + offsetInnerA, innerB + offsetInnerB,
					sampleColorAt(innerA, color, gradient, globalAlpha),
					sampleColorAt(innerB, color, gradient, globalAlpha), out);
		}

		LineJoin effectiveJoin = lineJoin;
		float denom = 1.0f + dot;
		if (effectiveJoin == LineJoin::Miter) {
			float cosHalfAngle = std::sqrt(std::max(0.0f, denom * 0.5f));
			if (cosHalfAngle < 1e-4f || 1.0f / cosHalfAngle > std::max(miterLimit, 1.0f)) {
				effectiveJoin = LineJoin::Bevel;
			}
		}

		switch (effectiveJoin) {
		case LineJoin::Miter: {
			Vec2 miterTip = joint + (n0 + n1) * (sign * halfWidth / denom);
			appendStrokeTriangle(joint, outerA, miterTip, color, gradient, globalAlpha, subdivisions,
					out);
			appendStrokeTriangle(joint, miterTip, outerB, color, gradient, globalAlpha, subdivisions,
					out);
			if (featherWidth > 0.0f) {
				Vec2 offsetA = direction(joint, outerA) * featherWidth;
				Vec2 offsetTip = direction(joint, miterTip) * featherWidth;
				Vec2 offsetB = direction(joint, outerB) * featherWidth;
				appendFeatherQuad(outerA, miterTip, outerA + offsetA, miterTip + offsetTip,
						sampleColorAt(outerA, color, gradient, globalAlpha),
						sampleColorAt(miterTip, color, gradient, globalAlpha), out);
				appendFeatherQuad(miterTip, outerB, miterTip + offsetTip, outerB + offsetB,
						sampleColorAt(miterTip, color, gradient, globalAlpha),
						sampleColorAt(outerB, color, gradient, globalAlpha), out);
			}
			break;
		}
		case LineJoin::Round:
			appendRoundJoin(joint, outerA, outerB, halfWidth, color, gradient, globalAlpha,
					subdivisions, featherWidth, out);
			break;
		case LineJoin::Bevel:
			appendStrokeTriangle(joint, outerA, outerB, color, gradient, globalAlpha, subdivisions,
					out);
			if (featherWidth > 0.0f) {
				Vec2 offsetA = direction(joint, outerA) * featherWidth;
				Vec2 offsetB = direction(joint, outerB) * featherWidth;
				appendFeatherQuad(outerA, outerB, outerA + offsetA, outerB + offsetB,
						sampleColorAt(outerA, color, gradient, globalAlpha),
						sampleColorAt(outerB, color, gradient, globalAlpha), out);
			}
			break;
		}
	}

}

/**
 * @brief Standard even-odd ray-casting point-in-polygon test, casting a horizontal ray toward +X.
 *
 * @param point Point to test, local space.
 * @param polygon Polygon points, treated as closed.
 * @return `true` if `point` lies inside `polygon`. A point exactly on the boundary resolves either
 * way -- immaterial here, since this is only used to build the nesting relationship between
 * subpaths (`classifySubpathsForFill`), never to decide a fill pixel directly.
 */
bool pointInPolygon(const Vec2& point, const std::vector<Vec2>& polygon) {
	bool inside = false;
	for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
		const Vec2& pi = polygon[i];
		const Vec2& pj = polygon[j];
		if ((pi.y > point.y) != (pj.y > point.y)
				&& point.x < (pj.x - pi.x) * (point.y - pi.y) / (pj.y - pi.y) + pi.x) {
			inside = !inside;
		}
	}
	return inside;
}

/**
 * @brief Whether a point lies on a polygon's outline, to within `tolerance`.
 */
bool isOnBoundary(const Vec2& point, const std::vector<Vec2>& polygon, double tolerance) {
	for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
		const double edgeX = static_cast<double>(polygon[i].x) - polygon[j].x;
		const double edgeY = static_cast<double>(polygon[i].y) - polygon[j].y;
		const double toX = static_cast<double>(point.x) - polygon[j].x;
		const double toY = static_cast<double>(point.y) - polygon[j].y;
		const double lengthSquared = edgeX * edgeX + edgeY * edgeY;
		const double t = lengthSquared > 0.0
				? std::clamp((toX * edgeX + toY * edgeY) / lengthSquared, 0.0, 1.0) : 0.0;
		const double dx = toX - t * edgeX;
		const double dy = toY - t * edgeY;
		if (dx * dx + dy * dy <= tolerance * tolerance) {
			return true;
		}
	}
	return false;
}

/**
 * @brief Picks a point of `subpath` that tells on which side of `other` it lies: one off `other`'s
 * outline, where `pointInPolygon` answers arbitrarily. A vertex first, then an edge midpoint; the
 * first vertex if the two contours coincide everywhere.
 */
Vec2 containmentTestPoint(const std::vector<Vec2>& subpath, const std::vector<Vec2>& other,
		double tolerance) {
	for (const Vec2& point : subpath) {
		if (!isOnBoundary(point, other, tolerance)) {
			return point;
		}
	}
	for (std::size_t i = 0, j = subpath.size() - 1; i < subpath.size(); j = i++) {
		const Vec2 middle = (subpath[i] + subpath[j]) * 0.5f;
		if (!isOnBoundary(middle, other, tolerance)) {
			return middle;
		}
	}
	return subpath[0];
}

/**
 * @brief Per-subpath result of `classifySubpathsForFill`: which subpaths cut a hole in an enclosing
 * one, per the active `FillRule`, and which one that is.
 */
struct FillClassification {
	/** @brief `true` for a subpath `fill()` treats as a hole rather than its own filled region. */
	std::vector<bool> isHole;
	/** @brief Index of the nearest enclosing subpath, or `NO_PARENT` at the top level; meaningless
	 * where `isHole` is `false`. */
	std::vector<std::size_t> parent;
	/** @brief Sentinel `parent` value for a subpath with no enclosing subpath. */
	static constexpr std::size_t NO_PARENT = static_cast<std::size_t>(-1);
};

/**
 * @brief Groups a path's subpaths into a nesting tree -- by point-in-polygon containment of each
 * subpath against every other, through a point off the other's outline -- and decides, per `rule`, which ones are holes
 * cut into their nearest enclosing subpath rather than solid regions of their own.
 *
 * `EvenOdd`: a subpath nested an odd number of levels deep is always a hole of its nearest
 * enclosing subpath, regardless of either one's winding direction -- matching the real API exactly,
 * since even-odd only ever looks at crossing parity. `NonZero`: additionally requires the nested
 * subpath to wind the opposite way from its parent (`polygonSignedArea` opposite sign) -- a subpath
 * nested the same way as its parent still adds fill rather than cutting it, matching the real
 * API's winding-number rule for the properly-nested case this engine supports (see `Canvas`'s class
 * documentation for the self-intersecting-subpath case it doesn't).
 *
 * Containment is assumed transitive (if B is nested in A and C is nested in B, C is nested in A
 * too), true for the properly-nested paths -- rings, letterforms with counters, cutout shapes --
 * this classification is built for; a single pass counting direct containments per subpath already
 * gives the correct nesting depth under that assumption.
 *
 * @param subpaths Pointer to every subpath's points, in order, none null; each treated as closed.
 * Taken by pointer rather than by value because `Canvas::fill` has them in its own `subpaths`
 * already and nothing here (nor in the triangulation after it) modifies a point.
 * @param rule Fill rule to classify against.
 * @return One `isHole`/`parent` entry per subpath.
 */
FillClassification classifySubpathsForFill(const std::vector<const std::vector<Vec2>*>& subpaths,
		FillRule rule) {
	std::size_t n = subpaths.size();
	FillClassification result;
	result.isHole.assign(n, false);
	result.parent.assign(n, FillClassification::NO_PARENT);

	/* One axis-aligned bounding box per subpath, so the containment matrix below can reject a pair
	 * that cannot possibly nest in constant time instead of walking every edge of a polygon the
	 * test point is nowhere near. The matrix is n^2 point-in-polygon tests, each linear in the
	 * tested subpath's point count, which is what would degrade a path built from many subpaths --
	 * exactly the "one draw call for a dashed border, or a face's separate eyes and mouth" usage
	 * the class documentation encourages. Building the boxes is one extra pass over the points, and
	 * containment implies box containment, so rejecting on the box can never drop a real nesting. */
	std::vector<Vec2> boundsMin(n);
	std::vector<Vec2> boundsMax(n);
	for (std::size_t i = 0; i < n; ++i) {
		if (subpaths[i]->size() < 3) {
			continue;
		}
		Vec2 lowest = (*subpaths[i])[0];
		Vec2 highest = lowest;
		for (const Vec2& point : *subpaths[i]) {
			lowest.x = std::min(lowest.x, point.x);
			lowest.y = std::min(lowest.y, point.y);
			highest.x = std::max(highest.x, point.x);
			highest.y = std::max(highest.y, point.y);
		}
		boundsMin[i] = lowest;
		boundsMax[i] = highest;
	}

	/* n x n containment matrix, flattened to a single vector<uint8_t> indexed [j * n + i]: a
	 * vector<vector<bool>> would make n separate heap allocations per call, per frame, for what is
	 * otherwise just a bitmap. */
	std::vector<uint8_t> contains(n * n, 0);
	for (std::size_t i = 0; i < n; ++i) {
		if (subpaths[i]->size() < 3) {
			continue;
		}
		for (std::size_t j = 0; j < n; ++j) {
			if (j == i || subpaths[j]->size() < 3) {
				continue;
			}
			if (boundsMin[i].x < boundsMin[j].x || boundsMax[i].x > boundsMax[j].x
					|| boundsMin[i].y < boundsMin[j].y || boundsMax[i].y > boundsMax[j].y) {
				continue;
			}
			/* A few ulps of the coordinates, or a hundred-thousandth of the contour's size. */
			const double magnitude = std::max({std::fabs(boundsMin[j].x), std::fabs(boundsMin[j].y),
					std::fabs(boundsMax[j].x), std::fabs(boundsMax[j].y)});
			const double extent = std::max(boundsMax[j].x - boundsMin[j].x, boundsMax[j].y - boundsMin[j].y);
			const double tolerance = std::max(magnitude * 4e-7, extent * 1e-5);
			if (pointInPolygon(containmentTestPoint(*subpaths[i], *subpaths[j], tolerance), *subpaths[j])) {
				contains[j * n + i] = 1;
			}
		}
	}

	std::vector<int> depth(n, 0);
	for (std::size_t i = 0; i < n; ++i) {
		for (std::size_t j = 0; j < n; ++j) {
			if (contains[j * n + i]) {
				++depth[i];
			}
		}
	}

	for (std::size_t i = 0; i < n; ++i) {
		std::size_t bestParent = FillClassification::NO_PARENT;
		int bestDepth = -1;
		for (std::size_t j = 0; j < n; ++j) {
			if (contains[j * n + i] && depth[j] > bestDepth) {
				bestDepth = depth[j];
				bestParent = j;
			}
		}
		result.parent[i] = bestParent;

		if (depth[i] % 2 == 0 || bestParent == FillClassification::NO_PARENT) {
			result.isHole[i] = false;
		} else if (rule == FillRule::EvenOdd) {
			result.isHole[i] = true;
		} else {
			result.isHole[i] = polygonSignedArea(*subpaths[i])
					* polygonSignedArea(*subpaths[bestParent]) < 0.0f;
		}
	}

	return result;
}

/**
 * @brief Cross-product-derived signed area of a triangle, twice its true area with sign encoding
 * winding -- the building block both `buildRing`'s convexity test and `pointInOrOnTriangle` share.
 *
 * @param a First corner.
 * @param b Second corner.
 * @param c Third corner.
 * @return `(b - a) x (c - a)`; only its sign matters to either caller, never its label.
 */
float signedTriangleArea2(const Vec2& a, const Vec2& b, const Vec2& c) {
	return (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
}

/**
 * @brief Whether `p` lies inside or on the boundary of triangle `abc`, independent of its winding
 * direction.
 *
 * @param a First corner.
 * @param b Second corner.
 * @param c Third corner.
 * @param p Point to test.
 * @return `true` if `p` is inside or exactly on an edge of `abc` -- boundary counts as inside, the
 * conservative choice `findHoleBridge`'s refinement search wants.
 */
bool pointInOrOnTriangle(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& p) {
	float d1 = signedTriangleArea2(a, b, p);
	float d2 = signedTriangleArea2(b, c, p);
	float d3 = signedTriangleArea2(c, a, p);
	bool hasNeg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
	bool hasPos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
	return !(hasNeg && hasPos);
}

/**
 * @brief Whether the ring vertex `p` forbids clipping the ear `abc`: `p` lies inside the triangle or on one
 * of its edges, without being at the same coordinates as one of its corners.
 *
 * A vertex exactly on the ear's boundary must block it. On the diagonal `ac` in particular, clipping the
 * ear would leave `p` on the edge of the remaining ring, and later ears then overlap the triangles already
 * emitted (visible as a thin sliver of double alpha, or a flipped triangle, on a coastline with nearly
 * collinear points). A strict test misses that case.
 *
 * A vertex at the same coordinates as a corner never blocks: `spliceBridge` plants duplicates of the bridge
 * endpoints at the exact same coordinates as the vertex it duplicates, and counting those as "inside" would
 * block every ear touching the bridge and stall the whole triangulation (it reproduces on any
 * square-with-a-centered-square-hole).
 *
 * @param a First corner.
 * @param b Second corner.
 * @param c Third corner.
 * @param p Point to test.
 * @return `true` if `p` blocks the ear.
 */
bool blocksEar(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& p) {
	if ((p.x == a.x && p.y == a.y) || (p.x == b.x && p.y == b.y) || (p.x == c.x && p.y == c.y)) {
		return false;
	}
	return pointInOrOnTriangle(a, b, c, p);
}

/**
 * @brief One vertex of the doubly linked ring `triangulatePolygonWithHoles` clips ears from --
 * `prev`/`next` are indices into the same arena rather than pointers, so the whole triangulation
 * (outer contour, every bridged-in hole, and the duplicated bridge endpoints) can live in one
 * `std::vector` without per-node allocation.
 */
struct EarClipNode {
	Vec2 point;
	std::size_t prev;
	std::size_t next;
};

/**
 * @brief Appends nodes for a polygon's points to the ear-clipping arena, linked into a closed ring,
 * forcing a chosen winding direction and dropping (near-)duplicate consecutive points.
 *
 * The forced winding matters once a hole is bridged into an outer ring (`spliceBridge`): ear
 * clipping's convexity test (`signedTriangleArea2`'s sign) must mean the same thing at every vertex
 * of the merged ring, and that only holds if the outer contour and every hole wind opposite ways
 * before merging -- the standard requirement this kind of hole-bridging triangulation relies on.
 *
 * @param rawPoints Polygon points, treated as closed regardless of the source subpath's own
 * `closed` flag, matching `fill()`.
 * @param wantNegativeArea `true` to force `polygonSignedArea(points) <= 0`, reversing the point
 * order first if it isn't already; `false` to force it `>= 0`. `triangulatePolygonWithHoles` passes
 * `false` for the outer contour and `true` for every hole -- see its documentation for why they
 * need to disagree, and `findHoleBridge`'s use of the outer ring's forced sign in its own
 * ray-crossing test for why it's specifically this direction and not the reverse.
 * @param arena Node arena the new ring's nodes are appended to.
 * @return The new ring's start node index, or `SIZE_MAX` if fewer than 3 points survive
 * deduplication.
 */
std::size_t buildRing(const std::vector<Vec2>& rawPoints, bool wantNegativeArea,
		std::vector<EarClipNode>& arena) {
	constexpr float EPSILON = 1e-6f;

	std::vector<Vec2> points;
	points.reserve(rawPoints.size());
	for (const Vec2& p : rawPoints) {
		if (points.empty() || distance(points.back(), p) >= EPSILON) {
			points.push_back(p);
		}
	}
	if (points.size() >= 2 && distance(points.front(), points.back()) < EPSILON) {
		points.pop_back();
	}
	if (points.size() < 3) {
		return static_cast<std::size_t>(-1);
	}

	float area = polygonSignedArea(points);
	if ((wantNegativeArea && area > 0.0f) || (!wantNegativeArea && area < 0.0f)) {
		std::reverse(points.begin(), points.end());
	}

	std::size_t start = arena.size();
	for (std::size_t i = 0; i < points.size(); ++i) {
		std::size_t prev = start + (i == 0 ? points.size() - 1 : i - 1);
		std::size_t next = start + (i + 1) % points.size();
		arena.push_back(EarClipNode{points[i], prev, next});
	}

	return start;
}

/**
 * @brief Whether the segment from the ring vertex `index` to `target` starts on the inner side of the ring.
 *
 * A vertex already used by a bridge exists twice at the same coordinates; only one of the two copies faces a
 * given hole, and bridging to the other one crosses the ring.
 */
bool isLocallyInside(std::size_t index, const Vec2& target, const std::vector<EarClipNode>& arena) {
	const Vec2& previous = arena[arena[index].prev].point;
	const Vec2& point = arena[index].point;
	const Vec2& next = arena[arena[index].next].point;
	bool leftOfOutgoing = signedTriangleArea2(point, next, target) >= 0.0f;
	bool leftOfIncoming = signedTriangleArea2(previous, point, target) >= 0.0f;
	return signedTriangleArea2(previous, point, next) > 0.0f ? leftOfOutgoing && leftOfIncoming
			: leftOfOutgoing || leftOfIncoming;
}

/**
 * @brief Finds the outer-ring vertex a hole ring should bridge to: casts a ray from the hole's
 * leftmost point toward -X, takes the nearest crossing's rightward endpoint as a first candidate,
 * then refines it against any outer vertex that would otherwise sit inside the bridge triangle --
 * the standard two-step construction earcut-style triangulators use to merge a hole into the outer
 * ring without the bridge edge crossing the outer boundary.
 *
 * The ray is cast one float step above the hole's own leftmost point (`rayY` below): a ray passing exactly
 * through another ring vertex can register zero, one or two crossings there, and `arc` puts vertices of
 * circles centered on the same line at exactly the same height. The step must stay that small: one
 * proportional to the ordinate is metres wide far from the origin and picks an edge the hole does not face.
 *
 * @param holeLeftmost Index (into `arena`) of the hole ring's leftmost point -- see
 * `triangulatePolygonWithHoles`, which finds it before calling this.
 * @param outerStart Index of any node on the current combined outer ring (already merged with any
 * previously-bridged holes).
 * @param arena Node arena both rings live in.
 * @return Index of the outer-ring vertex to bridge to; falls back to the outer vertex nearest the
 * hole in the degenerate case where the hole's leftmost point crosses no outer edge (a hole
 * classification that didn't actually land inside its claimed parent).
 */
std::size_t findHoleBridge(std::size_t holeLeftmost, std::size_t outerStart,
		const std::vector<EarClipNode>& arena) {
	float hx = arena[holeLeftmost].point.x;
	float hy = arena[holeLeftmost].point.y;

	float rayY = std::nextafter(hy, std::numeric_limits<float>::infinity());

	float bestX = -std::numeric_limits<float>::infinity();
	std::size_t bridge = static_cast<std::size_t>(-1);

	std::size_t p = outerStart;
	do {
		const Vec2& a = arena[p].point;
		const Vec2& b = arena[arena[p].next].point;
		if (rayY <= a.y && rayY >= b.y && a.y != b.y) {
			float x = a.x + (rayY - a.y) * (b.x - a.x) / (b.y - a.y);
			if (x <= hx && x > bestX) {
				bestX = x;
				bridge = a.x < b.x ? p : arena[p].next;
			}
		}
		p = arena[p].next;
	} while (p != outerStart);

	if (bridge == static_cast<std::size_t>(-1)) {
		/* No outer edge lies to the left of the hole (a hole that does not actually sit inside its
		 * claimed parent): the vertex nearest the hole is the bridge least likely to cross the
		 * outline, where `outerStart` is an arbitrary one that can cut straight through it. */
		std::size_t nearest = outerStart;
		float nearestDistance = std::numeric_limits<float>::infinity();
		p = outerStart;
		do {
			float d = distance(arena[p].point, Vec2(hx, hy));
			if (d < nearestDistance) {
				nearestDistance = d;
				nearest = p;
			}
			p = arena[p].next;
		} while (p != outerStart);

		return nearest;
	}

	Vec2 rayPoint(bestX, hy);
	std::size_t best = bridge;
	float bestTangent = std::numeric_limits<float>::infinity();
	p = bridge;
	do {
		const Vec2& candidate = arena[p].point;
		if (candidate.x <= hx && candidate.x >= arena[bridge].point.x
				&& pointInOrOnTriangle(Vec2(hx, hy), arena[bridge].point, rayPoint, candidate)
				&& isLocallyInside(p, Vec2(hx, hy), arena)) {
			float dx = hx - candidate.x;
			float tangent = dx != 0.0f ? std::fabs(hy - candidate.y) / dx
					: std::numeric_limits<float>::infinity();
			if (tangent < bestTangent) {
				bestTangent = tangent;
				best = p;
			}
		}
		p = arena[p].next;
	} while (p != bridge);

	return best;
}

/**
 * @brief Merges a hole ring into an outer ring by duplicating the two bridge endpoints and splicing
 * the hole's traversal in between, so the pair becomes one continuous ring ear clipping can run on.
 *
 * Relies on a neat property of the node-relinking used to *split* one ring into two: run against two
 * nodes that are already in *separate* rings instead, the exact same relinking *joins* them into one
 * -- it only ever rewires `next`/`prev` links, which don't know or care which ring a node started in.
 *
 * @param outerBridge Node on the outer ring the hole is bridged to (from `findHoleBridge`).
 * @param holeLeftmost Node on the hole ring the bridge starts from.
 * @param arena Node arena both rings live in; grows by two nodes (the duplicated endpoints), needed
 * so the outer ring's and the hole's own original traversal both still close up correctly on the two
 * sides of the bridge.
 */
void spliceBridge(std::size_t outerBridge, std::size_t holeLeftmost,
		std::vector<EarClipNode>& arena) {
	std::size_t outerDup = arena.size();
	arena.push_back(EarClipNode{arena[outerBridge].point, 0, 0});
	std::size_t holeDup = arena.size();
	arena.push_back(EarClipNode{arena[holeLeftmost].point, 0, 0});

	std::size_t outerNext = arena[outerBridge].next;
	std::size_t holePrev = arena[holeLeftmost].prev;

	arena[outerBridge].next = holeLeftmost;
	arena[holeLeftmost].prev = outerBridge;

	arena[outerDup].next = outerNext;
	arena[outerNext].prev = outerDup;

	arena[holeDup].next = outerDup;
	arena[outerDup].prev = holeDup;

	arena[holePrev].next = holeDup;
	arena[holeDup].prev = holePrev;
}

/** @brief Which ring vertices forbid clipping an ear. */
enum class EarBlocking {
	/** Any vertex in the triangle, except one at the coordinates of a corner: see `blocksEar`. */
	LENIENT,
	/** Only a reflex or flat vertex, the duplicate of a corner included: see `blocksEarStrictly`. */
	STRICT
};

/** @brief What one ear clipping pass produced. */
struct ClippedRing {
	std::vector<Vec2> triangles;
	/** Vertices still in the ring when no ear could be found any more; 0 when the ring was fully filled. */
	std::size_t unfilledVertices;
};

/**
 * @brief The stricter counterpart of `blocksEar`, for rings where a hole touches the outline or another hole.
 *
 * There a vertex exists twice at the same coordinates, and ignoring every copy of a corner lets an ear cover
 * the hole. Here only the copy of the first corner is ignored, and convex vertices never block.
 *
 * @param a First corner.
 * @param b Second corner.
 * @param c Third corner.
 * @param index Ring vertex tested.
 * @param arena Node arena the ring lives in.
 * @return `true` if the vertex blocks the ear.
 */
bool blocksEarStrictly(const Vec2& a, const Vec2& b, const Vec2& c, std::size_t index,
		const std::vector<EarClipNode>& arena) {
	const Vec2& point = arena[index].point;
	if (point.x == a.x && point.y == a.y) {
		return false;
	}
	return pointInOrOnTriangle(a, b, c, point)
			&& signedTriangleArea2(arena[arena[index].prev].point, point, arena[arena[index].next].point) <= 0.0f;
}

/**
 * @brief Unlinks the ring vertices that enclose no area: repeated points and points on a straight edge.
 *
 * @param node A node of the ring; moved to a node still in it if vertices are removed.
 * @param remaining Vertex count of the ring, updated; never brought below 3.
 * @param arena Node arena the ring lives in.
 * @return `true` if at least one vertex was removed.
 */
bool removeFlatVertices(std::size_t& node, std::size_t& remaining, std::vector<EarClipNode>& arena) {
	bool removed = false;
	std::size_t current = node;
	for (std::size_t visits = remaining; visits > 0 && remaining > 3; --visits) {
		std::size_t prev = arena[current].prev;
		std::size_t next = arena[current].next;
		const Vec2& point = arena[current].point;
		const Vec2& following = arena[next].point;
		if ((point.x == following.x && point.y == following.y)
				|| signedTriangleArea2(arena[prev].point, point, following) == 0.0f) {
			arena[prev].next = next;
			arena[next].prev = prev;
			--remaining;
			removed = true;
			node = next;
		}
		current = next;
	}
	return removed;
}

/**
 * @brief Clips ears off a ring until three vertices are left or no ear can be found.
 *
 * @param arena Node arena, taken by value since clipping rewires it.
 * @param ringStart Any node of the ring, holes already bridged in.
 * @param blocking Which vertices forbid an ear. `STRICT` also drops flat vertices when it finds no ear.
 * @return The triangles and the number of vertices left unfilled.
 */
ClippedRing clipEars(std::vector<EarClipNode> arena, std::size_t ringStart, EarBlocking blocking) {
	std::vector<Vec2> triangles;

	std::size_t remaining = 0;
	std::size_t node = ringStart;
	do {
		++remaining;
		node = arena[node].next;
	} while (node != ringStart);

	std::size_t stall = 0;
	while (remaining > 3 && stall < remaining) {
		std::size_t prev = arena[node].prev;
		std::size_t next = arena[node].next;
		const Vec2& a = arena[prev].point;
		const Vec2& b = arena[node].point;
		const Vec2& c = arena[next].point;

		bool isEar = signedTriangleArea2(a, b, c) > 0.0f;
		if (isEar) {
			std::size_t scan = arena[next].next;
			while (scan != prev) {
				if (blocking == EarBlocking::STRICT ? blocksEarStrictly(a, b, c, scan, arena)
						: blocksEar(a, b, c, arena[scan].point)) {
					isEar = false;
					break;
				}
				scan = arena[scan].next;
			}
		}

		if (isEar) {
			triangles.push_back(a);
			triangles.push_back(b);
			triangles.push_back(c);

			arena[prev].next = next;
			arena[next].prev = prev;
			--remaining;
			stall = 0;
			node = next;
		} else {
			node = next;
			++stall;
			if (blocking == EarBlocking::STRICT && stall >= remaining
					&& removeFlatVertices(node, remaining, arena)) {
				stall = 0;
			}
		}
	}

	if (remaining == 3) {
		triangles.push_back(arena[arena[node].prev].point);
		triangles.push_back(arena[node].point);
		triangles.push_back(arena[arena[node].next].point);
		remaining = 0;
	}

	return ClippedRing{std::move(triangles), remaining};
}

/** @brief Area enclosed by a ring of the arena, summed relative to its first point to keep precision. */
double ringAreaOf(std::size_t ringStart, const std::vector<EarClipNode>& arena) {
	const Vec2& origin = arena[ringStart].point;
	double doubledArea = 0.0;
	std::size_t node = arena[ringStart].next;
	while (arena[node].next != ringStart) {
		doubledArea += signedTriangleArea2(origin, arena[node].point, arena[arena[node].next].point);
		node = arena[node].next;
	}
	return std::fabs(doubledArea) / 2.0;
}

/** @brief Total area of a flat triangle list, overlaps counted as many times as they occur. */
double areaOfTriangles(const std::vector<Vec2>& triangles) {
	double doubledArea = 0.0;
	for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
		doubledArea += std::fabs(signedTriangleArea2(triangles[i], triangles[i + 1], triangles[i + 2]));
	}
	return doubledArea / 2.0;
}

/**
 * @brief Appends a flat triangle list -- from `triangulatePolygonWithHoles` -- to a fill's vertex
 * list, flat-colored or gradient-sampled, the same per-triangle coloring choice every other fill
 * path in this file makes.
 *
 * @param triangles Triangle corners, three `Vec2` per triangle (`triangulatePolygonWithHoles`'s
 * return shape).
 * @param color Color written to every vertex when `gradient` is empty; ignored otherwise.
 * @param gradient Gradient to sample each triangle's vertices from instead of `color`, or an empty
 * pointer for a flat fill.
 * @param globalAlpha Opacity every gradient-sampled color is scaled by; ignored for a flat fill.
 * @param out Destination vector the triangles are appended to.
 */
void appendTrianglesAsFill(const std::vector<Vec2>& triangles, const Color& color,
		const CanvasGradient* gradient, float globalAlpha, std::vector<Vertex>& out) {
	if (triangles.size() < 3) {
		return;
	}

	/* A triangulation of many pieces (a concave path, a hole-bridged shape) shouldn't spend full
	 * resolution on each of its already-small triangles -- see gradientSubdivisionsFor. */
	uint32_t subdivisions = gradient ? gradientSubdivisionsFor(triangles.size() / 3) : 0;

	for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
		if (gradient) {
			appendGradientTriangle(triangles[i], triangles[i + 1], triangles[i + 2], *gradient,
					globalAlpha, subdivisions, out);
		} else {
			out.emplace_back(triangles[i], color);
			out.emplace_back(triangles[i + 1], color);
			out.emplace_back(triangles[i + 2], color);
		}
	}
}

/**
 * @brief One polyline a dash pattern leaves "on".
 */
struct DashRun {
	std::vector<Vec2> points;
	bool closed;
};

/**
 * @brief Splits a subpath's points -- plus, if closed, the closing segment back to the first point
 * -- into the polylines a dash pattern leaves "on", the segmentation `setLineDash`'s real API
 * counterpart applies before stroking.
 *
 * Each returned polyline is open even when the source subpath was (the one exception: a pattern
 * under `minPatternLength` returns the subpath whole, still closed, so it keeps its start joint): a dash run that
 * happens to butt against the subpath's own closing seam is not stitched back together, so a closed,
 * fully-dashed path always shows a cap at its start point. Every original path point that falls
 * inside a dash-on run is preserved (not just the run's endpoints), so `stroke()` still applies
 * `lineJoin`/`miterLimit` at those interior joints -- only the run's two ends are dash-boundary
 * cuts, finished per the current `lineCap` like any other open endpoint (`buildStrokeVertices`
 * doesn't distinguish a dash cut from a subpath's own loose end).
 *
 * @param points Subpath points, in order.
 * @param closed `true` to also dash the closing segment from the last point back to the first.
 * @param dashPattern Alternating on/off lengths; must sum to a positive length (checked by the
 * caller via `setLineDash`'s validation).
 * @param dashOffset Distance into the pattern the dashing starts at, in path length units.
 * @param minPatternLength Shortest pattern period, in the same units, that is still dashed. A
 * pattern shorter than this is far below what a pixel can show, and cutting a long path into
 * millions of sub-pixel dashes would only cost time and memory (down to a loop that never ends once
 * a dash is smaller than the `float` resolution at the current position), so the path is returned
 * as one solid run instead. `0` disables the shortcut.
 * @return One polyline per dash-on run, each holding at least 2 points; empty if the pattern sums to
 * zero or the subpath has fewer than 2 points (including the closing segment). At most
 * `MAX_DASHES_PER_SUBPATH` runs are produced; the rest of the path is left undashed.
 */
std::vector<DashRun> buildDashedPolylines(const std::vector<Vec2>& points, bool closed,
		const std::vector<float>& dashPattern, float dashOffset, float minPatternLength) {
	constexpr std::size_t MAX_DASHES_PER_SUBPATH = 16384;

	std::vector<DashRun> result;

	if (points.size() < 2) {
		return result;
	}

	std::size_t segmentCount = points.size() - 1 + (closed ? 1 : 0);
	if (segmentCount == 0) {
		return result;
	}

	float patternLength = 0.0f;
	for (float length : dashPattern) {
		patternLength += length;
	}
	if (patternLength <= 0.0f) {
		return result;
	}

	if (patternLength < minPatternLength) {
		/* Kept closed: stroked open it would get caps at the start point instead of a join. */
		result.push_back(DashRun{ points, closed });
		return result;
	}

	/* Normalize the offset into [0, patternLength), then walk the pattern to find which dash it
	 * lands in and how much of that dash is left -- `remaining` from here on always means "distance
	 * left to travel before the current on/off state flips". */
	float pos = std::fmod(dashOffset, patternLength);
	if (pos < 0.0f) {
		pos += patternLength;
	}

	std::size_t dashIndex = 0;
	while (pos >= dashPattern[dashIndex]) {
		pos -= dashPattern[dashIndex];
		dashIndex = (dashIndex + 1) % dashPattern.size();
	}
	float remaining = dashPattern[dashIndex] - pos;
	bool on = (dashIndex % 2) == 0;

	std::vector<Vec2> current;
	if (on) {
		current.push_back(points[0]);
	}

	for (std::size_t i = 0; i < segmentCount; ++i) {
		const Vec2& a = points[i];
		const Vec2& b = points[(i + 1) % points.size()];

		float segmentLength = distance(a, b);
		if (segmentLength <= 0.0f) {
			continue;
		}

		float traveled = 0.0f;
		while (segmentLength - traveled > remaining) {
			traveled += remaining;
			Vec2 splitPoint = a + (b - a) * (traveled / segmentLength);

			if (on) {
				current.push_back(splitPoint);
				if (current.size() >= 2) {
					result.push_back(DashRun{ std::move(current), false });
				}
				current.clear();

				if (result.size() >= MAX_DASHES_PER_SUBPATH) {
					return result;
				}
			} else {
				current.clear();
				current.push_back(splitPoint);
			}

			on = !on;
			dashIndex = (dashIndex + 1) % dashPattern.size();
			remaining = dashPattern[dashIndex];
		}

		remaining -= (segmentLength - traveled);
		if (on) {
			current.push_back(b);
		}
	}

	if (on && current.size() >= 2) {
		result.push_back(DashRun{ std::move(current), false });
	}

	return result;
}

/**
 * @brief Whether a dash pattern actually cuts a line into runs, or leaves it solid.
 *
 * The real API stores whatever `setLineDash` was handed but strokes *solid* whenever the pattern's
 * lengths sum to zero -- an all-zero list is equivalent to an empty one there. So this, rather than
 * `lineDash.empty()`, is the test every stroking path makes before reaching for
 * `buildDashedPolylines`: `setLineDash({0, 0})` passes that setter's validation (nothing negative,
 * nothing non-finite) and would otherwise dash the line into runs of zero length, drawing nothing
 * at all where a solid line is expected.
 *
 * @param dashPattern Alternating on/off lengths, as `setLineDash` stored them.
 * @return `true` if the pattern has a positive total length and is worth applying; `false` for an
 * empty or all-zero one, meaning "stroke solid".
 */
bool dashPatternIsActive(const std::vector<float>& dashPattern) {
	float patternLength = 0.0f;
	for (float length : dashPattern) {
		patternLength += length;
	}
	return patternLength > 0.0f;
}

/**
 * @brief Shortest dash pattern period still worth cutting a path for, in local units: 1/16 of a
 * device pixel through the given transform. Below it the dashes are invisible, and
 * `buildDashedPolylines` strokes the path solid instead.
 *
 * @param transform Transform the dashed geometry will be drawn through.
 * @return The threshold in local units; `0` for a degenerate transform, which disables the
 * shortcut (`buildDashedPolylines`'s dash cap still bounds the work).
 */
float minDashPeriod(const Mat4& transform) {
	return pixelWidthToLocalUnits(transform, 1.0f / 16.0f);
}

/**
 * @brief Whether overlapping pieces of a stroke's geometry would show -- the test deciding whether it
 * is drawn with single coverage per pixel.
 *
 * @param color The stroke's flat color, already scaled by `globalAlpha` (white for a pattern).
 * @param gradient The stroke's gradient, or `nullptr`; translucent if `globalAlpha` is below 1 or
 * the gradient itself can produce a non-opaque pixel (`CanvasGradient::canBeTranslucent`).
 * @param globalAlpha Current `globalAlpha`.
 * @param operation Current composite operation: outside `SourceOver`, blending a pixel twice changes
 * it even when the color is opaque.
 * @param patterned Whether the stroke samples a pattern, whose texels may be transparent.
 * @return `true` if each pixel must be blended once only.
 */
bool strokeNeedsSingleCoverage(const Color& color, const CanvasGradient* gradient, float globalAlpha,
		CompositeOperation operation, bool patterned) {
	if (operation != CompositeOperation::SourceOver || patterned) {
		return true;
	}
	return gradient ? (globalAlpha < 1.0f || gradient->canBeTranslucent()) : color.a < 255;
}

/**
 * @brief Whether a pattern has a texture that can actually be sampled.
 *
 * `Canvas`'s fill/stroke paths treat a pattern whose texture is empty or failed to load the same
 * way `drawImage` treats one: a no-op, rather than falling back to some other fill.
 *
 * @param pattern Pattern to test, or `nullptr` for "no pattern set".
 * @return `true` if `pattern` is non-null and its texture is valid.
 */
bool patternIsUsable(const CanvasPattern* pattern) {
	return pattern && pattern->getTexture() && pattern->getTexture()->isValid();
}

} /* namespace */

/**
 * @brief Triangulates a simple (non-self-intersecting) polygon with zero or more holes into a flat
 * triangle list, via ear clipping with hole-bridging -- correct for a concave contour and for holes
 * nested directly inside it, unlike a naive fan from the first point.
 *
 * Each hole is bridged into the outer ring in turn (`findHoleBridge`/`spliceBridge`), turning the
 * whole region into one simple ring; ears (a convex vertex whose triangle with its two neighbors
 * contains no other ring vertex) are then clipped from that ring one at a time until only a triangle
 * remains. An outer contour or hole that is itself self-intersecting is not supported -- ear
 * clipping assumes a simple ring, so it simply finds no ear to clip once it reaches the crossing;
 * `stall` counts consecutive non-ears found while walking the ring, and a full lap (`stall` reaching
 * `remaining`) bails out with whatever triangles were already clipped rather than looping forever.
 *
 * Given external linkage (unlike its `buildRing`/`findHoleBridge`/`spliceBridge` helpers just
 * above, which stay file-local) so callers outside `Canvas::fill` -- e.g. a caller triangulating
 * a large, static polygon once at load time rather than rebuilding it from a `Path2D` every frame
 * -- can reuse the same ear-clipping code Canvas's own fill path is built on.
 *
 * @param outer Outer contour points, treated as closed.
 * @param holes Each hole's points, treated as closed; every hole is assumed to lie inside `outer` --
 * `Canvas::fill` establishes that via `classifySubpathsForFill` before calling in.
 * @return Triangle corners, three `Vec2` per triangle, winding order unspecified (2D fill draws
 * don't depend on it); empty if `outer` has fewer than 3 usable points.
 */
std::vector<Vec2> triangulatePolygonWithHoles(const std::vector<Vec2>& outer,
		const std::vector<const std::vector<Vec2>*>& holes) {
	std::vector<Vec2> triangles;

	std::vector<EarClipNode> arena;
	std::size_t ringStart = buildRing(outer, false, arena);
	if (ringStart == static_cast<std::size_t>(-1)) {
		return triangles;
	}

	/* Every hole ring is built into the arena up front, and only *then* bridged in, sorted by
	 * ascending leftmost-point X -- bridging them in caller-given order instead is a real bug this
	 * sort fixes, not a hypothetical: a hole's bridge is computed by ray-casting against whatever is
	 * in the ring *at that moment*, with no idea a hole bridged later will land in its path, so an
	 * earlier bridge can stretch straight through the space a later hole is about to occupy --
	 * corrupting the ring into something ear clipping (which assumes a simple, non-self-intersecting
	 * polygon) doesn't fail loudly on, but silently clips into wrong triangles for. Processing the
	 * hole closest to the outer boundary first (smallest leftmost X) rules this out: every hole
	 * processed afterward has an equal or larger leftmost X, so it can never turn out to have been
	 * sitting in an earlier hole's already-placed bridge path -- the same ordering earcut-style
	 * triangulators use. Reproduced by examples/canvasfillrules's two-holes panel: two circular
	 * holes orbiting diametrically opposite each other, at the orbit angle where both sit near the
	 * same horizontal line as the outer circle's own `arc` start point, so the first-processed hole's
	 * bridge cuts straight across where the second is about to be spliced in. */
	struct HoleEntry {
		std::size_t ringStart;
		std::size_t leftmost;
	};
	std::vector<HoleEntry> holeEntries;
	for (const std::vector<Vec2>* hole : holes) {
		std::size_t holeStart = buildRing(*hole, true, arena);
		if (holeStart == static_cast<std::size_t>(-1)) {
			continue;
		}

		std::size_t leftmost = holeStart;
		std::size_t p = holeStart;
		do {
			if (arena[p].point.x < arena[leftmost].point.x) {
				leftmost = p;
			}
			p = arena[p].next;
		} while (p != holeStart);

		holeEntries.push_back(HoleEntry{holeStart, leftmost});
	}

	std::sort(holeEntries.begin(), holeEntries.end(), [&arena](const HoleEntry& a, const HoleEntry& b) {
		return arena[a.leftmost].point.x < arena[b.leftmost].point.x;
	});

	for (const HoleEntry& entry : holeEntries) {
		std::size_t bridge = findHoleBridge(entry.leftmost, ringStart, arena);
		spliceBridge(bridge, entry.leftmost, arena);
	}

	const double ringArea = ringAreaOf(ringStart, arena);
	ClippedRing clipped = clipEars(arena, ringStart, EarBlocking::LENIENT);
	const double areaError = std::fabs(areaOfTriangles(clipped.triangles) - ringArea);
	if (clipped.unfilledVertices > 0 || areaError > ringArea * AREA_TOLERANCE_RELATIVE) {
		ClippedRing retried = clipEars(std::move(arena), ringStart, EarBlocking::STRICT);
		const double retriedError = std::fabs(areaOfTriangles(retried.triangles) - ringArea);
		if (retried.unfilledVertices == 0 ? retriedError <= areaError : retriedError < areaError) {
			clipped = std::move(retried);
		}
	}

	if (clipped.unfilledVertices > 0) {
		/* Neither rule found its way around the ring: it crosses itself (or a hole bridge did), which ear
		 * clipping cannot handle. The vertices left are not filled. Reported once per process rather than
		 * per frame. */
		static std::atomic<bool> reported(false);
		if (!reported.exchange(true)) {
			std::cerr << "[gl2d] Canvas: ear clipping stalled with " << clipped.unfilledVertices
					<< " vertices left; the path is probably self-intersecting and will be partly "
					"unfilled (reported once)" << std::endl;
		}
	}

	triangles = std::move(clipped.triangles);
	return triangles;
}

Canvas::Canvas(RenderWindow& target) : window(target) {
	stateStack.push_back(State());
}

void Canvas::save() {
	/* A save() with no matching restore() in a render loop would otherwise grow the stack, and every
	 * State's copy of the dash vector, without bound. Past the cap the call is counted instead of
	 * stored, so the matching restore() calls still pair up and only the innermost levels are lost. */
	if (stateStack.size() >= MAX_STATE_STACK_DEPTH) {
		++overflowedSaveCount;
		return;
	}

	stateStack.push_back(stateStack.back());
}

void Canvas::restore() {
	if (overflowedSaveCount > 0) {
		--overflowedSaveCount;
		return;
	}

	if (stateStack.size() <= 1) {
		return;
	}

	/* save()/restore() is the idiomatic way to isolate a transform or style change and is typically
	 * used far more often than clip()/resetClip() -- reapplying the scissor rect and rebuilding the
	 * stencil mask unconditionally on every restore() would cost a batch flush and a full-target
	 * stencil clear per call even when neither actually changed. */
	std::optional<IntRect> previousClipRect = currentState().clipRect;
	std::shared_ptr<const ClipMaskLayer> previousClipMask = currentState().clipMask;

	stateStack.pop_back();

	if (previousClipRect != currentState().clipRect) {
		applyClip();
	}
	if (previousClipMask != currentState().clipMask) {
		rebuildClipMask();
	}
}

void Canvas::resetTransform() {
	currentState().transform = Mat4::identity();
}

void Canvas::translate(float x, float y) {
	State& state = currentState();
	state.transform = Mat4::translatedBy(state.transform, Vec2(x, y));
}

void Canvas::rotate(float angleRadians) {
	State& state = currentState();
	state.transform = state.transform * Mat4::rotateZ(angleRadians);
}

void Canvas::scale(float x, float y) {
	State& state = currentState();
	state.transform = state.transform * Mat4::scale(Vec3(x, y, 1.0f));
}

void Canvas::setTransform(const Mat4& matrix) {
	currentState().transform = matrix;
}

const Mat4& Canvas::getTransform() const {
	return currentState().transform;
}

void Canvas::setFillColor(const Color& color) {
	State& state = currentState();
	state.fillColor = color;
	state.fillGradient.reset();
	state.fillPattern.reset();
}

const Color& Canvas::getFillColor() const {
	return currentState().fillColor;
}

void Canvas::setStrokeColor(const Color& color) {
	State& state = currentState();
	state.strokeColor = color;
	state.strokeGradient.reset();
	state.strokePattern.reset();
}

const Color& Canvas::getStrokeColor() const {
	return currentState().strokeColor;
}

std::shared_ptr<CanvasGradient> Canvas::createLinearGradient(float x0, float y0, float x1,
		float y1) {
	return std::make_shared<CanvasGradient>(x0, y0, x1, y1);
}

std::shared_ptr<CanvasGradient> Canvas::createRadialGradient(float x0, float y0, float r0,
		float x1, float y1, float r1) {
	return std::make_shared<CanvasGradient>(x0, y0, r0, x1, y1, r1);
}

void Canvas::setFillGradient(const std::shared_ptr<CanvasGradient>& gradient) {
	State& state = currentState();
	state.fillGradient = gradient;
	state.fillPattern.reset();
}

const std::shared_ptr<CanvasGradient>& Canvas::getFillGradient() const {
	return currentState().fillGradient;
}

void Canvas::setStrokeGradient(const std::shared_ptr<CanvasGradient>& gradient) {
	State& state = currentState();
	state.strokeGradient = gradient;
	state.strokePattern.reset();
}

const std::shared_ptr<CanvasGradient>& Canvas::getStrokeGradient() const {
	return currentState().strokeGradient;
}

std::shared_ptr<CanvasPattern> Canvas::createPattern(const std::shared_ptr<Texture2D>& texture,
		PatternRepetition repetition) {
	return std::make_shared<CanvasPattern>(texture, repetition);
}

void Canvas::setFillPattern(const std::shared_ptr<CanvasPattern>& pattern) {
	State& state = currentState();
	state.fillPattern = pattern;
	state.fillGradient.reset();
}

const std::shared_ptr<CanvasPattern>& Canvas::getFillPattern() const {
	return currentState().fillPattern;
}

void Canvas::setStrokePattern(const std::shared_ptr<CanvasPattern>& pattern) {
	State& state = currentState();
	state.strokePattern = pattern;
	state.strokeGradient.reset();
}

const std::shared_ptr<CanvasPattern>& Canvas::getStrokePattern() const {
	return currentState().strokePattern;
}

void Canvas::setLineWidth(float width) {
	if (!std::isfinite(width)) {
		return;
	}

	currentState().lineWidth = std::max(width, 0.0f);
}

float Canvas::getLineWidth() const {
	return currentState().lineWidth;
}

void Canvas::setLineJoin(LineJoin join) {
	currentState().lineJoin = join;
}

LineJoin Canvas::getLineJoin() const {
	return currentState().lineJoin;
}

void Canvas::setLineCap(LineCap cap) {
	currentState().lineCap = cap;
}

LineCap Canvas::getLineCap() const {
	return currentState().lineCap;
}

void Canvas::setMiterLimit(float limit) {
	if (!std::isfinite(limit)) {
		return;
	}

	currentState().miterLimit = std::max(limit, 1.0f);
}

float Canvas::getMiterLimit() const {
	return currentState().miterLimit;
}

void Canvas::setLineDash(const std::vector<float>& segments) {
	for (float length : segments) {
		if (!std::isfinite(length) || length < 0.0f) {
			return;
		}
	}

	State& state = currentState();
	state.lineDash = segments;
	if (segments.size() % 2 != 0) {
		state.lineDash.insert(state.lineDash.end(), segments.begin(), segments.end());
	}
}

const std::vector<float>& Canvas::getLineDash() const {
	return currentState().lineDash;
}

void Canvas::setLineDashOffset(float offset) {
	if (!std::isfinite(offset)) {
		return;
	}

	currentState().lineDashOffset = offset;
}

float Canvas::getLineDashOffset() const {
	return currentState().lineDashOffset;
}

void Canvas::setGlobalAlpha(float alpha) {
	if (!std::isfinite(alpha)) {
		return;
	}

	currentState().globalAlpha = std::clamp(alpha, 0.0f, 1.0f);
}

float Canvas::getGlobalAlpha() const {
	return currentState().globalAlpha;
}

void Canvas::setGlobalCompositeOperation(CompositeOperation operation) {
	currentState().compositeOperation = operation;
}

CompositeOperation Canvas::getGlobalCompositeOperation() const {
	return currentState().compositeOperation;
}

void Canvas::setAntialiasing(bool enabled) {
	currentState().antialiasingEnabled = enabled;
}

bool Canvas::isAntialiasingEnabled() const {
	return currentState().antialiasingEnabled;
}

void Canvas::setShadowColor(const Color& color) {
	currentState().shadowColor = color;
}

const Color& Canvas::getShadowColor() const {
	return currentState().shadowColor;
}

void Canvas::setShadowBlur(float blur) {
	if (!std::isfinite(blur)) {
		return;
	}

	currentState().shadowBlur = std::max(blur, 0.0f);
}

float Canvas::getShadowBlur() const {
	return currentState().shadowBlur;
}

void Canvas::setShadowOffsetX(float offset) {
	if (!std::isfinite(offset)) {
		return;
	}

	currentState().shadowOffsetX = offset;
}

float Canvas::getShadowOffsetX() const {
	return currentState().shadowOffsetX;
}

void Canvas::setShadowOffsetY(float offset) {
	if (!std::isfinite(offset)) {
		return;
	}

	currentState().shadowOffsetY = offset;
}

float Canvas::getShadowOffsetY() const {
	return currentState().shadowOffsetY;
}

bool Canvas::shadowIsVisible() const {
	return currentState().shadowColor.a > 0;
}

Color Canvas::shadowDrawColor() const {
	const State& state = currentState();
	return Color(state.shadowColor.r, state.shadowColor.g, state.shadowColor.b,
			static_cast<uint8_t>(static_cast<float>(state.shadowColor.a) * state.globalAlpha));
}

float Canvas::shadowFeatherWidth() const {
	const State& state = currentState();
	float blurFeather = pixelWidthToLocalUnits(state.transform, state.shadowBlur);
	if (state.antialiasingEnabled) {
		blurFeather = std::max(blurFeather, antialiasFeatherWidth(state.transform));
	}
	return blurFeather;
}

Mat4 Canvas::shadowTransform() const {
	const State& state = currentState();
	return Mat4::translatedBy(state.transform, Vec2(state.shadowOffsetX, state.shadowOffsetY));
}

void Canvas::submitShadowQuad(const Vec2& topLeft, const Vec2& size) {
	Color color = shadowDrawColor();
	float featherWidth = shadowFeatherWidth();

	Vec2 topRight = topLeft + Vec2(size.x, 0.0f);
	Vec2 bottomRight = topLeft + size;
	Vec2 bottomLeft = topLeft + Vec2(0.0f, size.y);
	std::vector<Vec2> corners = { topLeft, topRight, bottomRight, bottomLeft };

	std::vector<Vertex>& vertices = scratchVertices;
	vertices.clear();
	vertices.reserve(6 + corners.size() * 6);
	vertices.emplace_back(topLeft, color);
	vertices.emplace_back(topRight, color);
	vertices.emplace_back(bottomRight, color);
	vertices.emplace_back(topLeft, color);
	vertices.emplace_back(bottomRight, color);
	vertices.emplace_back(bottomLeft, color);

	appendPolygonAntialiasing(corners, color, nullptr, 1.0f, featherWidth, false, vertices);

	submitVertices(vertices, shadowTransform());
}

void Canvas::appendShadowStrokeVertices(const std::vector<Vec2>& points, bool closed,
		float halfWidth, std::vector<Vertex>& out) const {
	const State& state = currentState();
	Color color = shadowDrawColor();
	float featherWidth = shadowFeatherWidth();

	if (!dashPatternIsActive(state.lineDash)) {
		buildStrokeVertices(points, closed, halfWidth, state.lineJoin, state.lineCap,
				state.miterLimit, color, nullptr, 1.0f, featherWidth, out);
	} else {
		for (const DashRun& dash : buildDashedPolylines(points, closed, state.lineDash,
				state.lineDashOffset, minDashPeriod(state.transform))) {
			buildStrokeVertices(dash.points, dash.closed, halfWidth, state.lineJoin, state.lineCap,
					state.miterLimit, color, nullptr, 1.0f, featherWidth, out);
		}
	}
}

void Canvas::drawGlyphRun(const std::u32string& codepoints, const Vec2& origin, float scale,
		float radius, const Color& color, const Mat4& transform) {
	const State& state = currentState();
	const Font& font = *state.font;
	BlendMode blendMode = blendModeFor(state.compositeOperation);

	bool singleCoverage = radius > 0.0f
			&& (color.a < 255 || state.compositeOperation != CompositeOperation::SourceOver);
	if (singleCoverage && !textDilationShader) {
		textDilationShader = std::make_shared<Shader>(RenderWindow::getDefaultVertexSource(),
				DILATION_FRAGMENT_SOURCE);
	}
	singleCoverage = singleCoverage && textDilationShader->isValid();

	std::vector<Vertex>& vertices = scratchVertices;
	vertices.clear();
	std::size_t batched = 0;
	auto flushBatch = [&]() {
		if (batched > 0) {
			window.drawTrianglesSingleCoverage(transform, vertices.data(), vertices.size(), blendMode,
					font.getTexture(), textDilationShader);
			vertices.clear();
			batched = 0;
		}
	};

	Vec2 pen = origin;
	for (char32_t codepoint : codepoints) {
		const Font::Glyph* glyph = font.getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		Vec2 topLeft = pen + glyph->bearing * scale;
		Vec2 size = glyph->size * scale;
		pen.x += glyph->advance * scale;

		/* An outline-less glyph (a space) has no ink to draw or dilate. */
		if (size.x == 0.0f || size.y == 0.0f) {
			continue;
		}

		if (singleCoverage) {
			/* One quad grown by the radius. The glyph's index travels in texCoord.x, TEXT_SLOT apart,
			 * and names the atlas rectangle the shader must not sample outside of. */
			Vec2 uvPerUnit((glyph->texCoordMax.x - glyph->texCoordMin.x) / size.x,
					(glyph->texCoordMax.y - glyph->texCoordMin.y) / size.y);
			Vec2 grow(radius, radius);
			Vec2 uvGrow(radius * uvPerUnit.x, radius * uvPerUnit.y);
			Vec2 uvMin = glyph->texCoordMin - uvGrow;
			Vec2 uvMax = glyph->texCoordMax + uvGrow;
			Vec2 cornerMin = topLeft - grow;
			Vec2 cornerMax = topLeft + size + grow;
			float slot = TEXT_SLOT * static_cast<float>(batched);

			Vertex a(cornerMin, color);
			Vertex b(Vec2(cornerMax.x, cornerMin.y), color);
			Vertex c(cornerMax, color);
			Vertex d(Vec2(cornerMin.x, cornerMax.y), color);
			a.texCoord = Vec2(uvMin.x + slot, uvMin.y);
			b.texCoord = Vec2(uvMax.x + slot, uvMin.y);
			c.texCoord = Vec2(uvMax.x + slot, uvMax.y);
			d.texCoord = Vec2(uvMin.x + slot, uvMax.y);
			vertices.insert(vertices.end(), {a, b, c, a, c, d});

			const std::string bounds = "u_Bounds[" + std::to_string(batched) + "]";
			textDilationShader->setFloat4(bounds, Vec4(glyph->texCoordMin.x, glyph->texCoordMin.y,
					glyph->texCoordMax.x, glyph->texCoordMax.y));
			textDilationShader->setFloat2("u_Radius", uvGrow);
			if (++batched == TEXT_BATCH_GLYPHS) {
				flushBatch();
			}
		} else if (radius > 0.0f) {
			for (uint32_t i = 0; i < STROKE_TEXT_SAMPLES; ++i) {
				float angle = 2.0f * PI * static_cast<float>(i) / static_cast<float>(STROKE_TEXT_SAMPLES);
				Vec2 offset(radius * std::cos(angle), radius * std::sin(angle));
				window.drawQuad(Mat4::translatedBy(transform, topLeft + offset), size, color,
						font.getTexture(), nullptr, blendMode, glyph->texCoordMin, glyph->texCoordMax);
			}
		} else {
			window.drawQuad(Mat4::translatedBy(transform, topLeft), size, color, font.getTexture(),
					nullptr, blendMode, glyph->texCoordMin, glyph->texCoordMax);
		}
	}

	flushBatch();
}

void Canvas::applyClip() {
	const State& state = currentState();
	if (state.clipRect) {
		window.setScissor(*state.clipRect);
	} else {
		window.resetScissor();
	}
}

void Canvas::rebuildClipMask() {
	const State& state = currentState();

	std::vector<const ClipMaskLayer*> chain;
	for (const ClipMaskLayer* layer = state.clipMask.get(); layer != nullptr; layer = layer->parent.get()) {
		chain.push_back(layer);
	}
	std::reverse(chain.begin(), chain.end());

	/* A mask lives in one target's stencil buffer: the leaf's, and only the ancestors built there. */
	RenderWindow::ClipSurface surface;
	std::vector<RenderWindow::ClipLayer> layers;
	if (!chain.empty()) {
		const ClipMaskLayer& leaf = *chain.back();
		surface = RenderWindow::ClipSurface{leaf.framebuffer, leaf.targetWidth, leaf.targetHeight};
		for (const ClipMaskLayer* layer : chain) {
			if (layer->framebuffer == leaf.framebuffer) {
				layers.push_back({&layer->view, &layer->transform, layer->triangles.data(),
						layer->triangles.size()});
			}
		}
	}

	window.buildClipMask(surface, layers);
	clipMaskClearCount = window.getClearCount();
}

void Canvas::restoreClipAfterClear() {
	if (currentState().clipMask && clipMaskClearCount != window.getClearCount()) {
		rebuildClipMask();
	}
}

void Canvas::clip(FillRule rule) {
	clipSubpaths(currentPath.getSubpaths(), rule);
}

void Canvas::clip(const Path2D& path, FillRule rule) {
	clipSubpaths(path.getSubpaths(), rule);
}

void Canvas::clipSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule) {
	State& state = currentState();

	Vec2 minPoint(std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity());
	Vec2 maxPoint(-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity());
	bool any = false;
	for (const Subpath& subpath : pathSubpaths) {
		for (const Vec2& localPoint : subpath.points) {
			Vec3 worldPoint = transformPoint2D(state.transform, localPoint.x, localPoint.y);
			Vec2 pixel = window.mapCoordsToActiveTargetPixel(Vec2(worldPoint.x, worldPoint.y));
			minPoint.x = std::min(minPoint.x, pixel.x);
			minPoint.y = std::min(minPoint.y, pixel.y);
			maxPoint.x = std::max(maxPoint.x, pixel.x);
			maxPoint.y = std::max(maxPoint.y, pixel.y);
			any = true;
		}
	}

	/* Width and height run from the floored near edge to the *ceiled* far edge: ceil(max - min) alone
	 * would lose the partly covered last column/row whenever min has a fractional part (min 10.7, max
	 * 20.3 spans [10, 21), not [10, 20)). */
	IntRect pathRect;
	if (any) {
		int32_t left = static_cast<int32_t>(std::floor(minPoint.x));
		int32_t top = static_cast<int32_t>(std::floor(minPoint.y));
		pathRect = IntRect(left, top, static_cast<int32_t>(std::ceil(maxPoint.x)) - left,
				static_cast<int32_t>(std::ceil(maxPoint.y)) - top);
	}

	state.clipRect = state.clipRect ? intersectRects(*state.clipRect, pathRect) : pathRect;

	/* Exact-shape mask layer: the same classify-then-ear-clip triangulation fill() builds its own
	 * geometry from, minus the antialiasing feather (a binary stencil test has no edge to feather)
	 * and minus color/gradient/pattern (a mask-build pass draws with color output disabled, see
	 * RenderWindow::beginClipMaskBuild). An empty triangle list (no path, or a path with no fillable
	 * subpath) still becomes a real layer -- every deeper stencil test then fails everywhere, i.e.
	 * "clip to nothing", the same "clip to an empty region" the bounding box above already gives. */
	std::vector<const std::vector<Vec2>*> pathPoints;
	pathPoints.reserve(pathSubpaths.size());
	for (const Subpath& subpath : pathSubpaths) {
		pathPoints.push_back(&subpath.points);
	}
	FillClassification classification = classifySubpathsForFill(pathPoints, rule);

	auto layer = std::make_shared<ClipMaskLayer>();
	layer->transform = state.transform;
	layer->parent = state.clipMask;
	layer->view = window.getActiveView();
	const RenderWindow::ClipSurface surface = window.getActiveSurface();
	layer->framebuffer = surface.framebuffer;
	layer->targetWidth = surface.width;
	layer->targetHeight = surface.height;
	for (std::size_t i = 0; i < pathPoints.size(); ++i) {
		if (classification.isHole[i]) {
			continue;
		}

		std::vector<const std::vector<Vec2>*> holes;
		for (std::size_t j = 0; j < pathPoints.size(); ++j) {
			if (classification.isHole[j] && classification.parent[j] == i) {
				holes.push_back(pathPoints[j]);
			}
		}

		std::vector<Vec2> triangles = triangulatePolygonWithHoles(*pathPoints[i], holes);
		for (std::size_t t = 0; t + 2 < triangles.size(); t += 3) {
			layer->triangles.emplace_back(triangles[t]);
			layer->triangles.emplace_back(triangles[t + 1]);
			layer->triangles.emplace_back(triangles[t + 2]);
		}
	}
	state.clipMask = layer;

	applyClip();
	rebuildClipMask();
}

void Canvas::fillRect(float x, float y, float width, float height) {
	restoreClipAfterClear();
	const State& state = currentState();
	if (shadowIsVisible()) {
		submitShadowQuad(Vec2(x, y), Vec2(width, height));
	}
	submitQuad(Vec2(x, y), Vec2(width, height), withAlpha(state.fillColor), state.fillGradient,
			state.fillPattern);
}

void Canvas::strokeRect(float x, float y, float width, float height) {
	restoreClipAfterClear();
	const State& state = currentState();
	const std::shared_ptr<CanvasPattern>& pattern = state.strokePattern;
	if (state.strokePattern && !patternIsUsable(pattern.get())) {
		return;
	}

	Color color = pattern ? withAlpha(Color::WHITE) : withAlpha(state.strokeColor);
	const std::shared_ptr<CanvasGradient>& gradient = state.strokeGradient;
	const CanvasGradient* gradientForGeometry = pattern ? nullptr : gradient.get();
	float halfWidth = state.lineWidth * 0.5f;
	float featherWidth = state.antialiasingEnabled ? antialiasFeatherWidth(state.transform) : 0.0f;

	/* Nothing to stroke at all -- see stroke() for why a zero width has to bail rather than let a
	 * degenerate geometry through. */
	if (halfWidth <= 0.0f) {
		return;
	}

	if (shadowIsVisible()) {
		std::vector<Vec2> corners = { Vec2(x, y), Vec2(x + width, y), Vec2(x + width, y + height),
				Vec2(x, y + height) };
		std::vector<Vertex>& shadowVertices = scratchVertices;
		shadowVertices.clear();
		appendShadowStrokeVertices(corners, true, halfWidth, shadowVertices);
		submitVertices(shadowVertices, shadowTransform(), strokeNeedsSingleCoverage(shadowDrawColor(),
				nullptr, 1.0f, state.compositeOperation, false));
	}

	bool dashed = dashPatternIsActive(state.lineDash);

	/* The four-quad shortcut at the bottom draws square outer corners and four jointive border
	 * quads. That is only ever *equivalent* to stroking the rectangle as a path under all four of
	 * the conditions below, and quietly different under any other:
	 * - a Miter join is what makes a square corner right; Round and Bevel visibly aren't, and a
	 *   miterLimit under the ratio a 90-degree turn produces (1 / cos(45 degrees), i.e. sqrt(2))
	 *   bevels those corners even under Miter,
	 * - a dash pattern has to cut each border into runs before anything is drawn,
	 * - an antialiasing feather is extruded from every edge of every quad, including the four
	 *   seams the quads share with each other, so each one lays a translucent band over its
	 *   neighbour's fill -- invisible in an opaque color, four visible seams in anything else,
	 * - and a line wider than the rectangle's shorter side folds the side quads over the top and
	 *   bottom ones instead of butting against them, double-blending the overlap.
	 * Everything else goes through the same dash-then-stroke pipeline stroke() uses on an explicit
	 * rect() path, which handles all four correctly -- and in a single draw call, where the four
	 * quads cost one per quad as soon as a feather flushes the batch between them. */
	constexpr float RECT_CORNER_MITER_RATIO = 1.4142136f;
	bool squareCornersMatchTheJoin = state.lineJoin == LineJoin::Miter
			&& state.miterLimit >= RECT_CORNER_MITER_RATIO;
	bool quadsStayJointive = state.lineWidth <= std::min(std::abs(width), std::abs(height));

	if (dashed || featherWidth > 0.0f || !squareCornersMatchTheJoin || !quadsStayJointive) {
		bool singleCoverage = strokeNeedsSingleCoverage(color, gradientForGeometry, state.globalAlpha,
				state.compositeOperation, pattern != nullptr);
		std::vector<Vec2> corners = { Vec2(x, y), Vec2(x + width, y), Vec2(x + width, y + height),
				Vec2(x, y + height) };

		std::vector<Vertex>& vertices = scratchVertices;
		vertices.clear();
		if (!dashed) {
			buildStrokeVertices(corners, true, halfWidth, state.lineJoin, state.lineCap,
					state.miterLimit, color, gradientForGeometry, state.globalAlpha, featherWidth,
					vertices);
		} else {
			for (const DashRun& dash : buildDashedPolylines(corners, true, state.lineDash,
					state.lineDashOffset, minDashPeriod(state.transform))) {
				buildStrokeVertices(dash.points, dash.closed, halfWidth, state.lineJoin, state.lineCap,
						state.miterLimit, color, gradientForGeometry, state.globalAlpha, featherWidth,
						vertices, corners.size());
			}
		}

		if (pattern) {
			submitPatternVertices(vertices, *pattern, singleCoverage);
		} else {
			submitVertices(vertices, singleCoverage);
		}
		return;
	}

	/* The quads below assume a positive width and height, while HTML Canvas accepts negative ones (the
	 * rectangle then extends left/up from x/y). A stroked rectangle without a dash pattern covers the
	 * same pixels whichever corner it starts from, so normalizing here changes nothing else. */
	if (width < 0.0f) {
		x += width;
		width = -width;
	}
	if (height < 0.0f) {
		y += height;
		height = -height;
	}

	submitQuad(Vec2(x - halfWidth, y - halfWidth), Vec2(width + state.lineWidth, state.lineWidth),
			color, gradient, pattern);
	submitQuad(Vec2(x - halfWidth, y + height - halfWidth),
			Vec2(width + state.lineWidth, state.lineWidth), color, gradient, pattern);
	submitQuad(Vec2(x - halfWidth, y + halfWidth), Vec2(state.lineWidth, height - state.lineWidth),
			color, gradient, pattern);
	submitQuad(Vec2(x + width - halfWidth, y + halfWidth),
			Vec2(state.lineWidth, height - state.lineWidth), color, gradient, pattern);
}

void Canvas::submitQuad(const Vec2& topLeft, const Vec2& size, const Color& flatColor,
		const std::shared_ptr<CanvasGradient>& gradient,
		const std::shared_ptr<CanvasPattern>& pattern) {
	if (pattern && !patternIsUsable(pattern.get())) {
		return;
	}

	const State& state = currentState();
	float featherWidth = state.antialiasingEnabled ? antialiasFeatherWidth(state.transform) : 0.0f;
	const CanvasGradient* gradientForGeometry = pattern ? nullptr : gradient.get();

	/* A pattern samples its own texture color per pixel, so the geometry itself must carry plain
	 * white (scaled by globalAlpha) rather than `flatColor` -- which, for a pattern fill/stroke,
	 * is just whatever the *flat* fill/stroke color last happened to be (setFillColor/
	 * setFillPattern are independent state, so it can easily be stale), and would otherwise tint
	 * the pattern's own colors instead of leaving them alone. */
	Color effectiveFlatColor = pattern ? withAlpha(Color::WHITE) : flatColor;

	/* The one path in this file that keeps RenderWindow's quad batching: no gradient mesh and no
	 * feather means the whole quad is one drawQuad -- textured for a pattern, flat otherwise --
	 * which joins the pending batch instead of ending it. Every other path below builds vertices
	 * and submits them through drawPrimitives, which flushes that batch on its way in. */
	if (!gradientForGeometry && featherWidth <= 0.0f) {
		if (pattern) {
			window.drawQuad(Mat4::translatedBy(state.transform, topLeft), size,
					blendReadyColor(effectiveFlatColor), pattern->getTexture(), pattern->getShader(),
					blendModeFor(state.compositeOperation), pattern->texCoordAt(topLeft),
					pattern->texCoordAt(topLeft + size));
		} else {
			window.drawQuad(Mat4::translatedBy(state.transform, topLeft), size,
					blendReadyColor(effectiveFlatColor), nullptr, nullptr,
					blendModeFor(state.compositeOperation));
		}
		return;
	}

	Vec2 topRight = topLeft + Vec2(size.x, 0.0f);
	Vec2 bottomRight = topLeft + size;
	Vec2 bottomLeft = topLeft + Vec2(0.0f, size.y);
	std::vector<Vec2> corners = { topLeft, topRight, bottomRight, bottomLeft };

	std::vector<Vertex>& vertices = scratchVertices;
	vertices.clear();
	if (gradientForGeometry) {
		/* A quad is always 2 base triangles, so gradientSubdivisionsFor's scaling always resolves
		 * to the full GRADIENT_MESH_RESOLUTION here -- passed directly rather than through it.
		 * That only holds because a quad reaches this as *one* shape: strokeRect's four border
		 * quads no longer come through here whenever they would need a feather, which is what used
		 * to turn a gradient rectangle outline into four separate full-resolution meshes. */
		appendGradientTriangle(topLeft, topRight, bottomRight, *gradientForGeometry, state.globalAlpha,
				GRADIENT_MESH_RESOLUTION, vertices);
		appendGradientTriangle(topLeft, bottomRight, bottomLeft, *gradientForGeometry, state.globalAlpha,
				GRADIENT_MESH_RESOLUTION, vertices);
	} else {
		/* The feather below has to go through drawPrimitives, and drawPrimitives flushes the
		 * pending quad batch anyway -- so the quad rides along in the same vertex run rather than
		 * being batched only to have the very next call end the batch for it. One draw call for
		 * the pair, where splitting them costs two. A pattern's real per-pixel texture coordinate is
		 * filled in afterward by submitPatternVertices, from each vertex's own position -- these two
		 * triangles need nothing pattern-specific of their own. */
		vertices.reserve(vertices.size() + 6 + corners.size() * 6);
		vertices.emplace_back(topLeft, effectiveFlatColor);
		vertices.emplace_back(topRight, effectiveFlatColor);
		vertices.emplace_back(bottomRight, effectiveFlatColor);
		vertices.emplace_back(topLeft, effectiveFlatColor);
		vertices.emplace_back(bottomRight, effectiveFlatColor);
		vertices.emplace_back(bottomLeft, effectiveFlatColor);
	}

	appendPolygonAntialiasing(corners, effectiveFlatColor, gradientForGeometry, state.globalAlpha,
			featherWidth, false, vertices);

	if (pattern) {
		submitPatternVertices(vertices, *pattern);
	} else {
		submitVertices(vertices);
	}
}

void Canvas::submitVertices(std::vector<Vertex>& vertices, bool singleCoverage) {
	submitVertices(vertices, currentState().transform, singleCoverage);
}

void Canvas::submitVertices(std::vector<Vertex>& vertices, const Mat4& transform,
		bool singleCoverage) {
	if (vertices.empty()) {
		return;
	}

	const State& state = currentState();
	if (singleCoverage) {
		solidTrianglesFirst(vertices);
	}
	if (expectsPremultipliedSource(state.compositeOperation)) {
		premultiplyVertices(vertices);
	}

	if (singleCoverage) {
		window.drawTrianglesSingleCoverage(transform, vertices.data(), vertices.size(),
				blendModeFor(state.compositeOperation));
		return;
	}

	window.drawPrimitives(transform, vertices.data(), vertices.size(), PrimitiveType::Triangles,
			nullptr, blendModeFor(state.compositeOperation));
}

void Canvas::submitPatternVertices(std::vector<Vertex>& vertices, const CanvasPattern& pattern,
		bool singleCoverage) {
	if (vertices.empty() || !patternIsUsable(&pattern)) {
		return;
	}

	if (singleCoverage) {
		solidTrianglesFirst(vertices);
	}

	for (Vertex& vertex : vertices) {
		vertex.texCoord = pattern.texCoordAt(vertex.position);
	}

	const State& state = currentState();
	if (expectsPremultipliedSource(state.compositeOperation)) {
		premultiplyVertices(vertices);
	}

	if (singleCoverage) {
		window.drawTrianglesSingleCoverage(state.transform, vertices.data(), vertices.size(),
				blendModeFor(state.compositeOperation), pattern.getTexture(), pattern.getShader());
		return;
	}

	window.drawPrimitives(state.transform, vertices.data(), vertices.size(),
			PrimitiveType::Triangles, pattern.getShader(), blendModeFor(state.compositeOperation),
			pattern.getTexture());
}

Color Canvas::blendReadyColor(const Color& color) const {
	return expectsPremultipliedSource(currentState().compositeOperation) ? premultiplied(color)
			: color;
}

void Canvas::clearRect(float x, float y, float width, float height) {
	restoreClipAfterClear();
	const State& state = currentState();
	window.drawQuad(Mat4::translatedBy(state.transform, Vec2(x, y)), Vec2(width, height),
			Color::NO_COLOR, nullptr, nullptr, BlendMode::NONE);
}

void Canvas::beginPath() {
	currentPath.beginPath();
}

void Canvas::moveTo(float x, float y) {
	currentPath.moveTo(x, y);
}

void Canvas::lineTo(float x, float y) {
	currentPath.lineTo(x, y);
}

void Canvas::arc(float x, float y, float radius, float startAngle, float endAngle,
		bool counterclockwise) {
	currentPath.arc(x, y, radius, startAngle, endAngle, counterclockwise);
}

void Canvas::ellipse(float x, float y, float radiusX, float radiusY, float rotation,
		float startAngle, float endAngle, bool counterclockwise) {
	currentPath.ellipse(x, y, radiusX, radiusY, rotation, startAngle, endAngle, counterclockwise);
}

void Canvas::quadraticCurveTo(float controlX, float controlY, float x, float y) {
	currentPath.quadraticCurveTo(controlX, controlY, x, y);
}

void Canvas::bezierCurveTo(float control1X, float control1Y, float control2X, float control2Y,
		float x, float y) {
	currentPath.bezierCurveTo(control1X, control1Y, control2X, control2Y, x, y);
}

void Canvas::rect(float x, float y, float width, float height) {
	currentPath.rect(x, y, width, height);
}

void Canvas::roundRect(float x, float y, float width, float height, float radius) {
	currentPath.roundRect(x, y, width, height, radius);
}

void Canvas::closePath() {
	currentPath.closePath();
}

void Canvas::fill(FillRule rule) {
	fillSubpaths(currentPath.getSubpaths(), rule);
}

void Canvas::fill(const Path2D& path, FillRule rule) {
	fillSubpaths(path.getSubpaths(), rule);
}

void Canvas::fillSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule) {
	restoreClipAfterClear();
	const State& state = currentState();
	if (state.fillPattern && !patternIsUsable(state.fillPattern.get())) {
		return;
	}
	const CanvasPattern* pattern = state.fillPattern.get();
	Color color = pattern ? withAlpha(Color::WHITE) : withAlpha(state.fillColor);
	const CanvasGradient* gradient = pattern ? nullptr : state.fillGradient.get();
	float featherWidth = state.antialiasingEnabled ? antialiasFeatherWidth(state.transform) : 0.0f;

	/* Pointers into `pathSubpaths`, not copies of it: neither the classification nor the
	 * triangulation below writes to a point, and this runs on every fill of every frame. */
	std::vector<const std::vector<Vec2>*>& pathPoints = scratchPathPoints;
	pathPoints.clear();
	pathPoints.reserve(pathSubpaths.size());
	for (const Subpath& subpath : pathSubpaths) {
		pathPoints.push_back(&subpath.points);
	}
	FillClassification classification = classifySubpathsForFill(pathPoints, rule);

	/* Triangulated once, here: the shadow pass and the real fill draw the same geometry, and ear
	 * clipping is the expensive step. One entry per subpath; a hole's stays empty. */
	std::vector<std::vector<Vec2>> triangulations(pathPoints.size());
	for (std::size_t i = 0; i < pathPoints.size(); ++i) {
		if (classification.isHole[i]) {
			continue;
		}

		std::vector<const std::vector<Vec2>*> holes;
		for (std::size_t j = 0; j < pathPoints.size(); ++j) {
			if (classification.isHole[j] && classification.parent[j] == i) {
				holes.push_back(pathPoints[j]);
			}
		}

		triangulations[i] = triangulatePolygonWithHoles(*pathPoints[i], holes);
	}

	if (shadowIsVisible()) {
		Color shadowColorReady = shadowDrawColor();
		float shadowFeather = shadowFeatherWidth();

		std::vector<Vertex>& shadowVertices = scratchVertices;
		shadowVertices.clear();
		for (std::size_t i = 0; i < pathPoints.size(); ++i) {
			appendTrianglesAsFill(triangulations[i], shadowColorReady, nullptr, 1.0f, shadowVertices);
		}
		for (std::size_t i = 0; i < pathPoints.size(); ++i) {
			appendPolygonAntialiasing(*pathPoints[i], shadowColorReady, nullptr, 1.0f, shadowFeather,
					classification.isHole[i], shadowVertices);
		}
		submitVertices(shadowVertices, shadowTransform());
	}

	std::vector<Vertex>& vertices = scratchVertices;
	vertices.clear();
	for (std::size_t i = 0; i < pathPoints.size(); ++i) {
		appendTrianglesAsFill(triangulations[i], color, gradient, state.globalAlpha, vertices);
	}

	for (std::size_t i = 0; i < pathPoints.size(); ++i) {
		appendPolygonAntialiasing(*pathPoints[i], color, gradient, state.globalAlpha, featherWidth,
				classification.isHole[i], vertices);
	}

	if (pattern) {
		submitPatternVertices(vertices, *pattern);
	} else {
		submitVertices(vertices);
	}
}

void Canvas::stroke() {
	strokeSubpaths(currentPath.getSubpaths());
}

void Canvas::stroke(const Path2D& path) {
	strokeSubpaths(path.getSubpaths());
}

void Canvas::strokeSubpaths(const std::vector<Subpath>& pathSubpaths) {
	restoreClipAfterClear();
	const State& state = currentState();
	if (state.strokePattern && !patternIsUsable(state.strokePattern.get())) {
		return;
	}
	const CanvasPattern* pattern = state.strokePattern.get();
	Color color = pattern ? withAlpha(Color::WHITE) : withAlpha(state.strokeColor);
	const CanvasGradient* gradient = pattern ? nullptr : state.strokeGradient.get();
	float halfWidth = state.lineWidth * 0.5f;
	float featherWidth = state.antialiasingEnabled ? antialiasFeatherWidth(state.transform) : 0.0f;

	/* A zero line width draws nothing, matching a real canvas -- which won't even store a
	 * non-positive `lineWidth`, where this engine clamps it (see `setLineWidth`). Bailing here
	 * rather than letting the geometry through matters because of the antialiasing feather: the
	 * segment quads do collapse to zero area and disappear on their own, but the two feather bands
	 * along them don't -- each starts at full alpha on the centre line and fades outward, so a
	 * width of 0 would draw a blurred line about two pixels wide instead of nothing. */
	if (halfWidth <= 0.0f) {
		return;
	}

	if (shadowIsVisible()) {
		std::vector<Vertex>& shadowVertices = scratchVertices;
		shadowVertices.clear();
		for (const Subpath& subpath : pathSubpaths) {
			if (subpath.points.size() < 2) {
				continue;
			}
			appendShadowStrokeVertices(subpath.points, subpath.closed, halfWidth, shadowVertices);
		}
		submitVertices(shadowVertices, shadowTransform(), strokeNeedsSingleCoverage(shadowDrawColor(),
				nullptr, 1.0f, state.compositeOperation, false));
	}

	bool dashed = dashPatternIsActive(state.lineDash);

	std::vector<Vertex>& vertices = scratchVertices;
	vertices.clear();
	for (const Subpath& subpath : pathSubpaths) {
		if (subpath.points.size() < 2) {
			continue;
		}

		if (!dashed) {
			buildStrokeVertices(subpath.points, subpath.closed, halfWidth, state.lineJoin,
					state.lineCap, state.miterLimit, color, gradient, state.globalAlpha,
					featherWidth, vertices);
			continue;
		}

		for (const DashRun& dash : buildDashedPolylines(subpath.points, subpath.closed,
				state.lineDash, state.lineDashOffset, minDashPeriod(state.transform))) {
			buildStrokeVertices(dash.points, dash.closed, halfWidth, state.lineJoin, state.lineCap,
					state.miterLimit, color, gradient, state.globalAlpha, featherWidth, vertices,
					subpath.points.size());
		}
	}

	/* Drawn so each pixel blends once whenever that shows: the pieces overlap at every joint. */
	bool singleCoverage = strokeNeedsSingleCoverage(color, gradient, state.globalAlpha,
			state.compositeOperation, pattern != nullptr);
	if (pattern) {
		submitPatternVertices(vertices, *pattern, singleCoverage);
	} else {
		submitVertices(vertices, singleCoverage);
	}
}

bool Canvas::isPointInPath(float x, float y, FillRule rule) const {
	return isPointInPathSubpaths(currentPath.getSubpaths(), rule, x, y);
}

bool Canvas::isPointInPath(const Path2D& path, float x, float y, FillRule rule) const {
	return isPointInPathSubpaths(path.getSubpaths(), rule, x, y);
}

bool Canvas::isPointInPathSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule, float x,
		float y) const {
	const Mat4& transform = currentState().transform;
	Vec2 point(x, y);

	int totalCrossings = 0;
	int totalWinding = 0;
	for (const Subpath& subpath : pathSubpaths) {
		const std::vector<Vec2>& localPoints = subpath.points;
		std::size_t n = localPoints.size();
		if (n < 2) {
			continue;
		}

		/* Every subpath is treated as implicitly closed, exactly as fill() treats it -- the same
		 * "polygon" pointInPolygon/classifySubpathsForFill already assume for the fill-triangulation
		 * problem, here reused for the point-containment problem instead. */
		Vec3 previous3 = transformPoint2D(transform, localPoints[n - 1].x, localPoints[n - 1].y);
		Vec2 previous(previous3.x, previous3.y);
		for (std::size_t i = 0; i < n; ++i) {
			Vec3 current3 = transformPoint2D(transform, localPoints[i].x, localPoints[i].y);
			Vec2 current(current3.x, current3.y);

			if ((previous.y <= point.y) != (current.y <= point.y)) {
				float t = (point.y - previous.y) / (current.y - previous.y);
				float crossingX = previous.x + t * (current.x - previous.x);
				if (crossingX > point.x) {
					++totalCrossings;
					totalWinding += (current.y > previous.y) ? 1 : -1;
				}
			}

			previous = current;
		}
	}

	return rule == FillRule::EvenOdd ? (totalCrossings % 2) != 0 : totalWinding != 0;
}

bool Canvas::isPointInStroke(float x, float y) const {
	return isPointInStrokeSubpaths(currentPath.getSubpaths(), x, y);
}

bool Canvas::isPointInStroke(const Path2D& path, float x, float y) const {
	return isPointInStrokeSubpaths(path.getSubpaths(), x, y);
}

bool Canvas::isPointInStrokeSubpaths(const std::vector<Subpath>& pathSubpaths, float x, float y) const {
	const State& state = currentState();
	if (state.lineWidth <= 0.0f) {
		return false;
	}

	/* The point is tested against the very triangles stroke() would draw -- built by the same
	 * buildStrokeVertices, minus the antialiasing feather -- so lineCap, lineJoin, miterLimit and
	 * lineDash all count, and a non-uniform transform gives its true (elliptical) cross-section
	 * rather than a capsule at the average scale. */
	float halfWidth = state.lineWidth * 0.5f;
	bool dashed = dashPatternIsActive(state.lineDash);
	float dashMinPeriod = minDashPeriod(state.transform);

	Vec2 point(x, y);
	std::vector<Vertex> triangles;
	for (const Subpath& subpath : pathSubpaths) {
		if (subpath.points.size() < 2) {
			continue;
		}

		triangles.clear();
		if (!dashed) {
			buildStrokeVertices(subpath.points, subpath.closed, halfWidth, state.lineJoin,
					state.lineCap, state.miterLimit, Color::WHITE, nullptr, 1.0f, 0.0f, triangles);
		} else {
			for (const DashRun& dash : buildDashedPolylines(subpath.points, subpath.closed,
					state.lineDash, state.lineDashOffset, dashMinPeriod)) {
				buildStrokeVertices(dash.points, dash.closed, halfWidth, state.lineJoin, state.lineCap,
						state.miterLimit, Color::WHITE, nullptr, 1.0f, 0.0f, triangles);
			}
		}

		for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
			Vec3 a = transformPoint2D(state.transform, triangles[i].position.x, triangles[i].position.y);
			Vec3 b = transformPoint2D(state.transform, triangles[i + 1].position.x,
					triangles[i + 1].position.y);
			Vec3 c = transformPoint2D(state.transform, triangles[i + 2].position.x,
					triangles[i + 2].position.y);
			if (pointInOrOnTriangle(Vec2(a.x, a.y), Vec2(b.x, b.y), Vec2(c.x, c.y), point)) {
				return true;
			}
		}
	}

	return false;
}

void Canvas::drawImage(const std::shared_ptr<Texture2D>& texture, float dx, float dy) {
	/* isValid() too, in all three overloads: drawQuad falls back to the white texture for an
	 * invalid one, so the sized overloads would otherwise paint a white rectangle where this one,
	 * sized from the texture's 0x0, would paint nothing. */
	if (!texture || !texture->isValid()) {
		return;
	}

	drawImage(texture, dx, dy, static_cast<float>(texture->getWidth()),
			static_cast<float>(texture->getHeight()));
}

void Canvas::drawImage(const std::shared_ptr<Texture2D>& texture, float dx, float dy, float dWidth,
		float dHeight) {
	restoreClipAfterClear();
	if (!texture || !texture->isValid()) {
		return;
	}

	const State& state = currentState();
	if (shadowIsVisible()) {
		submitShadowQuad(Vec2(dx, dy), Vec2(dWidth, dHeight));
	}
	window.drawQuad(Mat4::translatedBy(state.transform, Vec2(dx, dy)), Vec2(dWidth, dHeight),
			blendReadyColor(withAlpha(Color::WHITE)), texture, nullptr,
			blendModeFor(state.compositeOperation));
}

void Canvas::drawImage(const std::shared_ptr<Texture2D>& texture, float sx, float sy, float sWidth,
		float sHeight, float dx, float dy, float dWidth, float dHeight) {
	restoreClipAfterClear();
	if (!texture || !texture->isValid()) {
		return;
	}

	const State& state = currentState();
	if (shadowIsVisible()) {
		submitShadowQuad(Vec2(dx, dy), Vec2(dWidth, dHeight));
	}

	float texWidth = static_cast<float>(texture->getWidth());
	float texHeight = static_cast<float>(texture->getHeight());

	Vec2 texCoordMin(texWidth > 0.0f ? sx / texWidth : 0.0f,
			texHeight > 0.0f ? sy / texHeight : 0.0f);
	Vec2 texCoordMax(texWidth > 0.0f ? (sx + sWidth) / texWidth : 1.0f,
			texHeight > 0.0f ? (sy + sHeight) / texHeight : 1.0f);

	window.drawQuad(Mat4::translatedBy(state.transform, Vec2(dx, dy)), Vec2(dWidth, dHeight),
			blendReadyColor(withAlpha(Color::WHITE)), texture, nullptr,
			blendModeFor(state.compositeOperation), texCoordMin, texCoordMax);
}

void Canvas::setFont(const std::shared_ptr<Font>& font) {
	currentState().font = font;
}

const std::shared_ptr<Font>& Canvas::getFont() const {
	return currentState().font;
}

void Canvas::setCharacterSize(float size) {
	currentState().characterSize = size;
}

float Canvas::getCharacterSize() const {
	return currentState().characterSize;
}

void Canvas::setTextAlign(TextAlign align) {
	currentState().textAlign = align;
}

TextAlign Canvas::getTextAlign() const {
	return currentState().textAlign;
}

void Canvas::setTextBaseline(TextBaseline baseline) {
	currentState().textBaseline = baseline;
}

TextBaseline Canvas::getTextBaseline() const {
	return currentState().textBaseline;
}

void Canvas::fillText(const std::string& text, float x, float y) {
	restoreClipAfterClear();
	const State& state = currentState();
	if (!state.font || !state.font->isValid()) {
		return;
	}

	decodeUtf8(text, scratchCodepoints);
	const std::u32string& codepoints = scratchCodepoints;

	float scale = state.characterSize / Font::BAKED_PIXEL_HEIGHT;
	Color color = blendReadyColor(withAlpha(state.fillColor));

	float startX = x;
	if (state.textAlign != TextAlign::Left) {
		startX += textAlignOffset(state.textAlign, measureText(codepoints).width);
	}
	float baselineY = y + textBaselineOffset(state.textBaseline, *state.font, scale);

	/* pen.y sits exactly on the baseline, matching Text::draw's convention (glyph->bearing is
	 * baseline-relative, negative for the part of a glyph above it) -- unlike that stray
	 * "- ascent" this replaced, which put the baseline a whole ascent below y instead of at it,
	 * silently contradicting this function's own "y is the baseline" doc above. Undetected before
	 * now because every existing fillText test used generous region scans rather than checking
	 * where the baseline itself actually fell.
	 *
	 * Unlike Text (which treats '\n' as a line break), a codepoint with no baked glyph -- '\n'
	 * included -- is simply skipped without moving the pen down, matching the real fillText: it
	 * lays a string out on one line, full stop. */
	if (shadowIsVisible()) {
		drawGlyphRun(codepoints, Vec2(startX, baselineY), scale,
				pixelWidthToLocalUnits(state.transform, state.shadowBlur * 0.5f),
				blendReadyColor(shadowDrawColor()), shadowTransform());
	}

	drawGlyphRun(codepoints, Vec2(startX, baselineY), scale, 0.0f, color, state.transform);
}

void Canvas::strokeText(const std::string& text, float x, float y) {
	restoreClipAfterClear();
	const State& state = currentState();
	if (!state.font || !state.font->isValid() || state.lineWidth <= 0.0f) {
		return;
	}

	decodeUtf8(text, scratchCodepoints);
	const std::u32string& codepoints = scratchCodepoints;

	float scale = state.characterSize / Font::BAKED_PIXEL_HEIGHT;
	Color color = blendReadyColor(withAlpha(state.strokeColor));

	float startX = x;
	if (state.textAlign != TextAlign::Left) {
		startX += textAlignOffset(state.textAlign, measureText(codepoints).width);
	}
	float baselineY = y + textBaselineOffset(state.textBaseline, *state.font, scale);

	float halfWidth = state.lineWidth * 0.5f;

	/* The shadow dilates outward from the stroke's own already-dilated silhouette, not the bare
	 * glyph -- see the class documentation's note on the text shadow approximation. */
	if (shadowIsVisible()) {
		drawGlyphRun(codepoints, Vec2(startX, baselineY), scale,
				halfWidth + pixelWidthToLocalUnits(state.transform, state.shadowBlur * 0.5f),
				blendReadyColor(shadowDrawColor()), shadowTransform());
	}

	drawGlyphRun(codepoints, Vec2(startX, baselineY), scale, halfWidth, color, state.transform);
}

Canvas::TextMetrics Canvas::measureText(const std::string& text) const {
	return measureText(decodeUtf8(text));
}

Canvas::TextMetrics Canvas::measureText(const std::u32string& codepoints) const {
	const State& state = currentState();

	TextMetrics metrics;
	if (!state.font || !state.font->isValid()) {
		return metrics;
	}

	float scale = state.characterSize / Font::BAKED_PIXEL_HEIGHT;
	for (char32_t codepoint : codepoints) {
		const Font::Glyph* glyph = state.font->getGlyph(codepoint);
		if (!glyph) {
			continue;
		}

		metrics.width += glyph->advance * scale;
	}

	return metrics;
}

ImageData Canvas::createImageData(int width, int height) const {
	return ImageData(width, height);
}

ImageData Canvas::getImageData(int x, int y, int width, int height) {
	/* Same negative-size normalization the real API's own getImageData applies: shift to the
	 * rectangle's actual left/top edge first, so the caller-visible rectangle (and the ImageData
	 * returned) always has an unambiguous top-left corner and a non-negative size. */
	if (width < 0) {
		x += width;
		width = -width;
	}
	if (height < 0) {
		y += height;
		height = -height;
	}

	ImageData result(width, height);
	if (result.getWidth() > 0 && result.getHeight() > 0) {
		window.readPixels(IntRect(x, y, width, height), result.data.data());
	}

	return result;
}

void Canvas::putImageData(const ImageData& imageData, int x, int y) {
	if (imageData.getWidth() == 0 || imageData.getHeight() == 0) {
		return;
	}

	window.writePixels(
			IntRect(x, y, static_cast<int32_t>(imageData.getWidth()),
					static_cast<int32_t>(imageData.getHeight())),
			imageData.data.data());
}

Canvas::State& Canvas::currentState() {
	return stateStack.back();
}

const Canvas::State& Canvas::currentState() const {
	return stateStack.back();
}

Color Canvas::withAlpha(const Color& color) const {
	return Color(color.r, color.g, color.b,
			static_cast<uint8_t>(static_cast<float>(color.a) * currentState().globalAlpha));
}

} /* namespace gl2d */
