#ifndef CANVAS_HPP_
#define CANVAS_HPP_

#include "gl2d/CanvasGradient.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Font.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Texture.hpp"
#include "gl2d/Vertex.hpp"

#include <memory>
#include <string>
#include <vector>

namespace gl2d {

class RenderWindow;

/**
 * @brief How `stroke()` fills the gap between two consecutive segments at a shared point, in the
 * style of the real API's `lineJoin`.
 *
 * Only the join at the *outer* (convex) side of a corner needs one of these three treatments -- the
 * inner (concave) side is always closed with a plain triangle, regardless of this setting, since a
 * miter/round join there would sit almost on top of the corner point anyway. See
 * `Canvas::setLineJoin`.
 */
enum class LineJoin {
	/** @brief Extends both edges until they meet at a point, unless that point would land farther
	 * than `Canvas::setMiterLimit` line widths away, in which case this join falls back to `Bevel`
	 * for that corner -- matching the real API's miter-limit fallback. */
	Miter,
	/** @brief Rounds the corner with an arc of radius `lineWidth / 2`, centered on the shared
	 * point. */
	Round,
	/** @brief Squares the corner off with a single flat triangle connecting the two edges
	 * directly -- the same shape a `Miter` join falls back to past the miter limit. */
	Bevel
};

/**
 * @brief How `stroke()` finishes an open subpath's two loose ends, in the style of the real API's
 * `lineCap`. Has no effect on a closed subpath, which has no loose ends to cap -- see
 * `Canvas::closePath`.
 */
enum class LineCap {
	/** @brief Ends the line exactly at its endpoint, with a flat edge perpendicular to the line --
	 * the real API's default. */
	Butt,
	/** @brief Ends the line with a half-circle of radius `lineWidth / 2`, centered on and bulging
	 * past the endpoint. */
	Round,
	/** @brief Ends the line with a flat edge, like `Butt`, but extended past the endpoint by half
	 * the line width first -- the same square extension every open endpoint got before this
	 * property existed. */
	Square
};

/**
 * @brief How a draw's color combines with what's already been drawn, in the style of the real
 * API's `globalCompositeOperation`. Only the subset of the real API's ~26 named operations that
 * map exactly onto a `BlendMode` factor pair -- see `Canvas`'s class documentation.
 */
enum class CompositeOperation {
	/** @brief Draws the new shape over the existing content -- the real API's default. */
	SourceOver,
	/** @brief Draws the new shape behind the existing content, showing through only where the
	 * existing content is transparent. */
	DestinationOver,
	/** @brief Adds the new shape's color to the existing content -- the real API's `"lighter"`,
	 * identical to `BlendMode::ADD`. */
	Lighter,
	/** @brief Discards the existing content wherever the new shape draws, keeping only the new
	 * shape there -- the real API's `"copy"`, identical to `BlendMode::NONE`. */
	Copy,
	/** @brief Shows only the non-overlapping parts of the new shape and the existing content,
	 * erasing wherever both are opaque. */
	Xor,
	/** @brief Multiplies the new shape's color with the existing content, identical to
	 * `BlendMode::MULTIPLY` -- darkens. */
	Multiply,
	/** @brief The inverse of `Multiply` -- lightens. */
	Screen
};

/**
 * @brief Which points a filled path's interior covers when subpaths overlap or nest, in the style
 * of the real API's `CanvasFillRule` -- see `Canvas::fill`.
 */
enum class FillRule {
	/** @brief A subpath nested inside another cuts a hole only if it winds the opposite direction
	 * from its parent; wound the same direction, it adds fill instead -- the real API's default. */
	NonZero,
	/** @brief A subpath nested an odd number of levels deep always cuts a hole in its nearest
	 * enclosing one, regardless of either one's winding direction. */
	EvenOdd
};

/**
 * @brief Horizontal alignment `fillText` places a string's `x` coordinate at, in the style of the
 * real API's `textAlign`.
 *
 * A smaller surface than the real API's five values: `Start`/`End` are omitted since `Canvas` has
 * no notion of text direction to tell them apart from `Left`/`Right`.
 */
enum class TextAlign {
	/** @brief `x` is the string's left edge -- the real API's default. */
	Left,
	/** @brief `x` is the string's horizontal center. */
	Center,
	/** @brief `x` is the string's right edge. */
	Right
};

/**
 * @brief Vertical alignment `fillText` places a string's `y` coordinate at, in the style of the
 * real API's `textBaseline`.
 *
 * A smaller surface than the real API's six values: `Hanging`/`Ideographic` (script-specific
 * baselines this engine has no metrics for) are omitted.
 */
enum class TextBaseline {
	/** @brief `y` is the alphabetic baseline -- the real API's default. */
	Alphabetic,
	/** @brief `y` is the top of the font's em box (`Font::getAscent()` above the baseline). */
	Top,
	/** @brief `y` is the vertical center of the font's em box. */
	Middle,
	/** @brief `y` is the bottom of the font's em box (`Font::getDescent()` below the baseline). */
	Bottom
};

/**
 * @brief An immediate-mode 2D drawing surface bound to a `RenderWindow`, in the style of the HTML5
 * `CanvasRenderingContext2D` API (`fillRect`/`strokeRect`, `beginPath`/`moveTo`/`lineTo`/`arc`/
 * `fill`/`stroke`, `save`/`restore`, a transform stack, `drawImage`, `fillText`).
 *
 * Unlike `RectangleShape`/`CircleShape`/`ConvexShape`, a `Canvas` is not a `Drawable`: every call
 * submits geometry to its `RenderWindow` right away (through the same public `drawQuad`/
 * `drawPrimitives` every built-in shape uses), the same way calling a `CanvasRenderingContext2D`
 * method paints immediately rather than deferring to some later "draw" step. It carries its own
 * transform/style state -- there is no `Transformable` to inherit, since a canvas's current
 * transformation matrix is pushed/popped by `save`/`restore` instead of set once per object.
 *
 * Deliberately a smaller surface than the real Canvas 2D API, each gap chosen to keep the
 * implementation built entirely on primitives `RenderWindow` already exposes:
 * - **Multiple subpaths, triangulated by ear clipping.** `moveTo` starts a new subpath alongside
 *   whatever ones `beginPath` hasn't discarded yet -- matching the real API's `Path2D`-like model --
 *   and `lineTo`/`arc` extend whichever subpath is current. `fill()`/`stroke()` each submit every
 *   subpath's geometry in one `drawPrimitives` call, so a shape built from several subpaths (a
 *   dashed outline's segments, a face's separate eyes and mouth) still costs one draw. `fill()`
 *   handles both a concave subpath and holes cut by a nested one (`FillRule::NonZero`/`EvenOdd`,
 *   see `Canvas::fill`), by ear clipping each outer contour together with the holes nested directly
 *   inside it into one triangle mesh, rather than the naive fan-from-first-point a convex-only
 *   shape would need. What's still missing, relative to a real `Path2D`: a **self-intersecting**
 *   single subpath (a path that crosses itself, like a figure-eight) -- ear clipping assumes a
 *   simple contour, so it stalls partway through one that isn't and fills only the part it managed
 *   to triangulate rather than raising an error or resolving the crossing by winding number.
 * - **Line caps and interior joints are both covered.** `setLineCap` picks how `stroke()` finishes
 *   an open subpath's two loose ends (`LineCap::Butt`/`Round`/`Square`, `Butt` by default, matching
 *   the real API), and interior joints honor `setLineJoin`/`setMiterLimit` like the real API's
 *   `lineJoin`/`miterLimit`.
 * - **Curves are polyline-approximated.** `quadraticCurveTo`/`bezierCurveTo` sample the curve into
 *   straight segments and append them to the current subpath, the same way `arc` samples a circular
 *   arc -- there's no dedicated curve primitive underneath, just more points for `fill`/`stroke` to
 *   work with.
 * - **`fillText` only, no `strokeText`.** `Font` bakes glyphs into a coverage bitmap atlas (see
 *   `Font.hpp`) with no vector contour data behind it, so there is nothing to trace a stroke along
 *   -- unlike a real browser's vector-outline fonts. An outlined look is `SdfText`'s job instead
 *   (`setOutlineColor`/`setOutlineThickness`, from its signed distance field), not `Canvas`'s.
 * - **Gradients are per-vertex, not per-pixel.** `setFillGradient`/`setStrokeGradient` accept a
 *   `CanvasGradient` (linear or radial, from `createLinearGradient`/`createRadialGradient`), but
 *   `fillRect`/`strokeRect`/`fill`/`stroke` apply it by subdividing their geometry into a fine mesh
 *   and sampling the gradient once per mesh vertex, the same curve-as-polyline trade `arc` makes --
 *   see `CanvasGradient`'s class documentation. Setting a flat color with `setFillColor`/
 *   `setStrokeColor` clears any gradient set on that style, and vice versa, matching the real
 *   API's single `fillStyle`/`strokeStyle` property being either one or the other. `fillText` does
 *   not consult the gradient, only the flat fill color -- a gradient set as the fill style shows
 *   through shapes but not text.
 * - **`globalCompositeOperation` is a fixed-function subset.** `setGlobalCompositeOperation`
 *   accepts a `CompositeOperation` rather than the real API's ~26 named modes: only the ones a
 *   `BlendMode` factor pair can reproduce on this engine's fixed-function blending
 *   (`SourceOver`/`DestinationOver`/`Lighter`/`Copy`/`Xor`/`Multiply`/`Screen`) -- the rest (the
 *   `source-in`/`-out`/`-atop` and `destination-in`/`-out`/`-atop` Porter-Duff family, and every
 *   separable blend mode beyond `Multiply`/`Screen`, like `overlay`/`darken`/`lighten`/
 *   `difference`) would need a shader that reads the destination, which this engine's blend-only
 *   pipeline has no way to give them.
 *   Four of the seven (`DestinationOver`/`Xor`/`Multiply`/`Screen`) only come out right on a source
 *   whose RGB has already been multiplied by its own alpha, since their factor pair has no
 *   `SrcAlpha` left to spend on it. `Canvas` premultiplies for them on the way out, so
 *   `globalAlpha` and a translucent fill/stroke color behave as they should -- but only for the
 *   colors it computes itself. A **texture** carrying its own per-texel alpha (`drawImage`, and
 *   `fillText`'s glyph coverage) is sampled inside the shader, past the point anything here can
 *   fold its alpha in: under those four operations, a partly transparent image or an antialiased
 *   glyph edge still composites as if it were opaque. Premultiplying a texture is the one part of
 *   this that needs the shader the paragraph above rules out.
 * - **Antialiasing is an extruded edge feather, not multisampling.** Every fill and stroke
 *   boundary is drawn with a thin extra band extruded outward from it, fading from the shape's own
 *   color to that same color at zero alpha, so edges read as smooth without the window needing a
 *   multisampled framebuffer -- `setAntialiasing` turns it off per state. Three consequences the
 *   real API doesn't have. The band's width is derived from the current transform's average scale
 *   *alone*, so an active `View` that zooms the whole scene isn't accounted for and the band comes
 *   out softer or harder than the one device pixel it aims at, by that zoom factor -- the same
 *   simplification the gradient mesh subdivision makes. It has to be submitted through
 *   `RenderWindow::drawPrimitives`, which ends the pending quad batch, so an antialiased
 *   `fillRect` costs a draw call of its own where an aliased one joins the batch. And it is
 *   ordinary geometry laid over the shape's own, so it double-blends wherever it overlaps
 *   something already drawn (below).
 * - **A translucent stroke darkens where its own geometry overlaps.** `stroke()` submits a
 *   triangle soup -- one quad per segment, a triangle closing each joint's inner side, the
 *   `lineJoin` geometry on its outer side, plus every feather band -- and around a joint those
 *   deliberately overlap. The real API composites a stroke as a *single* shape, so a
 *   half-transparent line is half-transparent everywhere; here each overlapping layer blends
 *   again, and an area covered twice at alpha `0.5` lands at `0.75` rather than `0.5`. It shows as a
 *   darker dot at every corner of a translucent thick line, and as a slightly darker silhouette
 *   around a translucent fill. Compositing it properly means drawing the whole stroke into a
 *   stencil or an offscreen target first, which this immediate, one-draw-call-per-shape design has
 *   nowhere to put; an opaque stroke -- the common case -- is unaffected, as is a translucent one
 *   with `setAntialiasing(false)` and no joints.
 * - **No patterns, shadows, clipping paths, or filters**, and no `arcTo` (the tangent-arc corner
 *   `lineTo`/`arc` can always be spelled out by hand), no `transform(...)` (only `setTransform`,
 *   which replaces the current matrix rather than multiplying into it -- `translate`/`rotate`/
 *   `scale` are the incremental route), and no `isPointInPath`/`isPointInStroke` hit-testing.
 * - **`rotate` takes radians**, not degrees -- the one place this engine departs from
 *   `Transformable::rotate`'s degrees, to match the real API's `ctx.rotate(radians)` exactly.
 */
class Canvas {
public:
	/**
	 * @brief Binds a canvas to a render window.
	 *
	 * Starts with the same defaults as a fresh `CanvasRenderingContext2D`: identity transform,
	 * opaque black fill/stroke, a 1-pixel line width, and full opacity.
	 *
	 * @param target Render window every draw call is submitted to; must outlive this canvas.
	 */
	explicit Canvas(RenderWindow& target);

	/**
	 * @brief Pushes a copy of the current transform and style state onto an internal stack.
	 *
	 * The counterpart of `restore()`. Does not affect the current path.
	 */
	void save();

	/**
	 * @brief Pops the last state pushed by `save()`, restoring the transform and style it captured.
	 *
	 * A no-op if the stack only holds the initial state (nothing left to restore to), matching the
	 * real API's behavior on an unbalanced `restore()`.
	 */
	void restore();

	/**
	 * @brief Resets the current transform to identity.
	 */
	void resetTransform();

	/**
	 * @brief Translates the current transform.
	 *
	 * @param x Horizontal offset, in the current coordinate system.
	 * @param y Vertical offset, in the current coordinate system.
	 */
	void translate(float x, float y);

	/**
	 * @brief Rotates the current transform around its local origin.
	 *
	 * @param angleRadians Rotation angle, in radians -- unlike `Transformable::rotate`, which takes
	 * degrees; see the class documentation for why this one differs.
	 */
	void rotate(float angleRadians);

	/**
	 * @brief Scales the current transform.
	 *
	 * @param x Horizontal scale factor.
	 * @param y Vertical scale factor.
	 */
	void scale(float x, float y);

	/**
	 * @brief Replaces the current transform outright.
	 *
	 * @param matrix New transform, taking the place of whatever `translate`/`rotate`/`scale` had
	 * accumulated.
	 */
	void setTransform(const Mat4& matrix);

	/**
	 * @brief Gets the current transform.
	 *
	 * @return The transform every subsequent draw call is placed through, until the next
	 * `translate`/`rotate`/`scale`/`setTransform`/`resetTransform`/`restore`.
	 */
	const Mat4& getTransform() const;

	/**
	 * @brief Sets the color used by `fillRect`/`fill`, and clears any gradient set by
	 * `setFillGradient` -- matching the real API's single `fillStyle` property being either a flat
	 * color or a gradient, never both.
	 *
	 * @param color New fill color.
	 */
	void setFillColor(const Color& color);

	/**
	 * @brief Gets the current fill color.
	 *
	 * @return The color `fillRect`/`fill` draw with.
	 */
	const Color& getFillColor() const;

	/**
	 * @brief Sets the color used by `strokeRect`/`stroke`, and clears any gradient set by
	 * `setStrokeGradient` -- see `setFillColor`'s note on `setFillGradient`.
	 *
	 * @param color New stroke color.
	 */
	void setStrokeColor(const Color& color);

	/**
	 * @brief Gets the current stroke color.
	 *
	 * @return The color `strokeRect`/`stroke` draw with.
	 */
	const Color& getStrokeColor() const;

	/**
	 * @brief Builds a linear gradient, in the coordinate system active when it is later drawn with
	 * (not this call's), for use with `setFillGradient`/`setStrokeGradient`.
	 *
	 * @param x0 Start point's X coordinate.
	 * @param y0 Start point's Y coordinate.
	 * @param x1 End point's X coordinate.
	 * @param y1 End point's Y coordinate.
	 * @return The new gradient, with no color stops yet -- add at least one with
	 * `CanvasGradient::addColorStop` before drawing with it.
	 */
	std::shared_ptr<CanvasGradient> createLinearGradient(float x0, float y0, float x1, float y1);

	/**
	 * @brief Builds a radial (two-circle) gradient, in the coordinate system active when it is
	 * later drawn with, for use with `setFillGradient`/`setStrokeGradient`.
	 *
	 * @param x0 Start circle center's X coordinate.
	 * @param y0 Start circle center's Y coordinate.
	 * @param r0 Start circle radius.
	 * @param x1 End circle center's X coordinate.
	 * @param y1 End circle center's Y coordinate.
	 * @param r1 End circle radius.
	 * @return The new gradient, with no color stops yet.
	 */
	std::shared_ptr<CanvasGradient> createRadialGradient(float x0, float y0, float r0, float x1,
			float y1, float r1);

	/**
	 * @brief Sets the gradient used by `fillRect`/`fill` instead of the flat fill color.
	 *
	 * @param gradient New fill gradient; an empty pointer reverts to the flat color set by
	 * `setFillColor` (also cleared implicitly by calling `setFillColor` again).
	 */
	void setFillGradient(const std::shared_ptr<CanvasGradient>& gradient);

	/**
	 * @brief Gets the current fill gradient.
	 *
	 * @return The gradient set by `setFillGradient`, or an empty pointer if the fill style is a
	 * flat color.
	 */
	const std::shared_ptr<CanvasGradient>& getFillGradient() const;

	/**
	 * @brief Sets the gradient used by `strokeRect`/`stroke` instead of the flat stroke color.
	 *
	 * @param gradient New stroke gradient; an empty pointer reverts to the flat color set by
	 * `setStrokeColor` (also cleared implicitly by calling `setStrokeColor` again).
	 */
	void setStrokeGradient(const std::shared_ptr<CanvasGradient>& gradient);

	/**
	 * @brief Gets the current stroke gradient.
	 *
	 * @return The gradient set by `setStrokeGradient`, or an empty pointer if the stroke style is
	 * a flat color.
	 */
	const std::shared_ptr<CanvasGradient>& getStrokeGradient() const;

	/**
	 * @brief Sets the width `strokeRect`/`stroke` draw lines with.
	 *
	 * The real API ignores a non-positive width and keeps the previous one; this clamps to 0
	 * instead, and `stroke`/`strokeRect` then draw nothing at all -- which is what an animation
	 * interpolating a width down through zero wants, rather than the line sticking at its last
	 * positive width.
	 *
	 * @param width New line width, in the current coordinate system's units; clamped to at least 0,
	 * where nothing is drawn.
	 */
	void setLineWidth(float width);

	/**
	 * @brief Gets the current line width.
	 *
	 * @return The width `strokeRect`/`stroke` draw lines with.
	 */
	float getLineWidth() const;

	/**
	 * @brief Sets how `stroke()` fills the outer corner at a joint between two segments.
	 *
	 * @param join New join style; see `LineJoin`.
	 */
	void setLineJoin(LineJoin join);

	/**
	 * @brief Gets the current line join style.
	 *
	 * @return The join style set by `setLineJoin`, `LineJoin::Miter` by default -- matching the real
	 * API's default `lineJoin`.
	 */
	LineJoin getLineJoin() const;

	/**
	 * @brief Sets how `stroke()` finishes an open subpath's two loose ends.
	 *
	 * @param cap New cap style; see `LineCap`.
	 */
	void setLineCap(LineCap cap);

	/**
	 * @brief Gets the current line cap style.
	 *
	 * @return The cap style set by `setLineCap`, `LineCap::Butt` by default -- matching the real
	 * API's default `lineCap`.
	 */
	LineCap getLineCap() const;

	/**
	 * @brief Sets the ratio a `LineJoin::Miter` corner's point may extend from the joint, measured
	 * in line widths, before `stroke()` falls back to `LineJoin::Bevel` for that corner.
	 *
	 * @param limit New miter limit, clamped to at least 1 -- the value below which even a straight
	 * line (an 180-degree "corner") would be beveled, matching the real API's clamp.
	 */
	void setMiterLimit(float limit);

	/**
	 * @brief Gets the current miter limit.
	 *
	 * @return The limit set by `setMiterLimit`, `10` by default -- matching the real API's default
	 * `miterLimit`.
	 */
	float getMiterLimit() const;

	/**
	 * @brief Sets the dash pattern `stroke()`/`strokeRect()` draw lines with, in the style of the
	 * real API's `setLineDash`.
	 *
	 * A call with any negative, infinite or NaN value is ignored outright, leaving the previous
	 * pattern in place, matching the real API. An odd-length list is duplicated and appended to
	 * itself to make it even (`[10, 5, 2]` becomes `[10, 5, 2, 10, 5, 2]`), the same normalization
	 * the real API applies, so the on/off meaning of each element doesn't flip from one loop of the
	 * pattern to the next. An empty list (the default) draws a solid line, and so does one whose
	 * lengths all happen to be `0` -- the real API treats a pattern of zero total length as no
	 * pattern at all, rather than as a line cut into zero-length dashes that would draw nothing.
	 * Such a list is still stored as given, so `getLineDash` returns what was set either way.
	 *
	 * @param segments Alternating on/off lengths, in the current coordinate system's units at the
	 * time of drawing; empty (or all zeros) clears the pattern back to a solid line.
	 */
	void setLineDash(const std::vector<float>& segments);

	/**
	 * @brief Gets the current dash pattern.
	 *
	 * @return The pattern set by `setLineDash`, already normalized to even length; empty for a solid
	 * line.
	 */
	const std::vector<float>& getLineDash() const;

	/**
	 * @brief Sets the distance into the dash pattern that `stroke()`/`strokeRect()` start drawing
	 * from, in the style of the real API's `lineDashOffset`.
	 *
	 * @param offset New offset, in the current coordinate system's units; may be negative, which
	 * shifts the pattern the other way.
	 */
	void setLineDashOffset(float offset);

	/**
	 * @brief Gets the current dash offset.
	 *
	 * @return The offset set by `setLineDashOffset`, `0` by default.
	 */
	float getLineDashOffset() const;

	/**
	 * @brief Sets the opacity every subsequent fill/stroke/image draw is multiplied by.
	 *
	 * @param alpha New opacity, clamped to `[0, 1]`; multiplies each color's existing alpha channel
	 * rather than replacing it, matching the real API's `globalAlpha`.
	 */
	void setGlobalAlpha(float alpha);

	/**
	 * @brief Gets the current global opacity.
	 *
	 * @return The opacity set by `setGlobalAlpha`, in `[0, 1]`.
	 */
	float getGlobalAlpha() const;

	/**
	 * @brief Sets how subsequent draws combine with what's already been drawn.
	 *
	 * @param operation New composite operation; see `CompositeOperation`.
	 */
	void setGlobalCompositeOperation(CompositeOperation operation);

	/**
	 * @brief Gets the current composite operation.
	 *
	 * @return The operation set by `setGlobalCompositeOperation`, `CompositeOperation::SourceOver`
	 * by default -- matching the real API's default `globalCompositeOperation`.
	 */
	CompositeOperation getGlobalCompositeOperation() const;

	/**
	 * @brief Enables or disables the antialiasing feather every fill/stroke boundary is drawn
	 * with, in the style of the real API's `imageSmoothingEnabled` but covering vector edges
	 * rather than `drawImage` resampling (which this engine doesn't smooth either way -- see the
	 * class documentation).
	 *
	 * A style property like `globalAlpha`, not a one-shot flag: it is captured and restored by
	 * `save`/`restore`, and applies to every `fillRect`/`strokeRect`/`fill`/`stroke` call made
	 * while it's set, not just the next one.
	 *
	 * @param enabled `true` (the default) to feather boundaries; `false` for hard edges, e.g. for
	 * pixel-art content where a soft edge would blur the art, or to save the extra geometry each
	 * feathered edge costs.
	 */
	void setAntialiasing(bool enabled);

	/**
	 * @brief Gets whether antialiasing is currently enabled.
	 *
	 * @return The value set by `setAntialiasing`, `true` by default.
	 */
	bool isAntialiasingEnabled() const;

	/**
	 * @brief Fills an axis-aligned rectangle with the current fill color.
	 *
	 * @param x Left edge, in the current coordinate system.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 */
	void fillRect(float x, float y, float width, float height);

	/**
	 * @brief Strokes an axis-aligned rectangle's outline with the current stroke color and line
	 * width, centered on the rectangle's edges.
	 *
	 * @param x Left edge, in the current coordinate system.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 */
	void strokeRect(float x, float y, float width, float height);

	/**
	 * @brief Makes an axis-aligned rectangle fully transparent, regardless of the current fill
	 * color.
	 *
	 * Drawn with `BlendMode::NONE` so the rectangle's pixels are overwritten to transparent rather
	 * than blended, matching the real API's `clearRect` erasing instead of painting.
	 *
	 * @param x Left edge, in the current coordinate system.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 */
	void clearRect(float x, float y, float width, float height);

	/**
	 * @brief Discards every subpath, starting a new, empty path.
	 */
	void beginPath();

	/**
	 * @brief Starts a new subpath at a point, leaving whatever subpaths came before it (since the
	 * last `beginPath`) in the path -- see the class documentation's note on multiple subpaths.
	 *
	 * @param x Point's X coordinate, in the current coordinate system.
	 * @param y Point's Y coordinate.
	 */
	void moveTo(float x, float y);

	/**
	 * @brief Appends a straight segment to the current subpath, from its last point to a new one.
	 *
	 * Behaves like `moveTo` if the path holds no subpath yet, matching the real API.
	 *
	 * @param x New point's X coordinate, in the current coordinate system.
	 * @param y New point's Y coordinate.
	 */
	void lineTo(float x, float y);

	/**
	 * @brief Appends points sampling an arc to the current subpath, connected to its last point (if
	 * any) by an implicit straight segment -- matching the real API. Behaves like starting a new
	 * subpath at the arc if the path holds no subpath yet.
	 *
	 * @param x Arc center's X coordinate, in the current coordinate system.
	 * @param y Arc center's Y coordinate.
	 * @param radius Arc radius.
	 * @param startAngle Starting angle, in radians, measured from the positive X axis.
	 * @param endAngle Ending angle, in radians.
	 * @param counterclockwise `true` to sweep from `startAngle` to `endAngle` the decreasing-angle
	 * way, `false` (the default) for the increasing-angle way -- matching the real API's `arc`.
	 */
	void arc(float x, float y, float radius, float startAngle, float endAngle,
			bool counterclockwise = false);

	/**
	 * @brief Appends points sampling an elliptical arc to the current subpath, connected to its
	 * last point (if any) by an implicit straight segment -- the same connection rule as `arc`,
	 * generalized to independent X/Y radii and an ellipse rotation. Behaves like starting a new
	 * subpath at the arc if the path holds no subpath yet.
	 *
	 * @param x Ellipse center's X coordinate, in the current coordinate system.
	 * @param y Ellipse center's Y coordinate.
	 * @param radiusX Ellipse radius along its own (unrotated) X axis.
	 * @param radiusY Ellipse radius along its own (unrotated) Y axis.
	 * @param rotation Ellipse's rotation, in radians, applied before `startAngle`/`endAngle` are
	 * measured -- matching the real API's `ellipse(x, y, radiusX, radiusY, rotation, ...)`.
	 * @param startAngle Starting angle, in radians, measured from the ellipse's own (rotated)
	 * positive X axis.
	 * @param endAngle Ending angle, in radians.
	 * @param counterclockwise `true` to sweep from `startAngle` to `endAngle` the decreasing-angle
	 * way, `false` (the default) for the increasing-angle way -- matching `arc`.
	 */
	void ellipse(float x, float y, float radiusX, float radiusY, float rotation, float startAngle,
			float endAngle, bool counterclockwise = false);

	/**
	 * @brief Appends a quadratic Bezier curve to the current subpath, from its last point through
	 * one control point to a new end point.
	 *
	 * Sampled into straight segments -- see the class documentation's note on curves. Behaves like
	 * `moveTo(x, y)` if the path holds no subpath yet, the same simplification `lineTo` makes.
	 *
	 * @param controlX Control point's X coordinate, in the current coordinate system.
	 * @param controlY Control point's Y coordinate.
	 * @param x End point's X coordinate.
	 * @param y End point's Y coordinate.
	 */
	void quadraticCurveTo(float controlX, float controlY, float x, float y);

	/**
	 * @brief Appends a cubic Bezier curve to the current subpath, from its last point through two
	 * control points to a new end point.
	 *
	 * Sampled into straight segments -- see the class documentation's note on curves. Behaves like
	 * `moveTo(x, y)` if the path holds no subpath yet, the same simplification `lineTo` makes.
	 *
	 * @param control1X First control point's X coordinate, in the current coordinate system.
	 * @param control1Y First control point's Y coordinate.
	 * @param control2X Second control point's X coordinate.
	 * @param control2Y Second control point's Y coordinate.
	 * @param x End point's X coordinate.
	 * @param y End point's Y coordinate.
	 */
	void bezierCurveTo(float control1X, float control1Y, float control2X, float control2Y, float x,
			float y);

	/**
	 * @brief Starts a new closed, axis-aligned rectangular subpath, leaving whatever subpaths came
	 * before it (since the last `beginPath`) in the path.
	 *
	 * Like the real API's `rect`, this leaves the path with a *further* new subpath open at
	 * `(x, y)`, so a `lineTo` that follows starts a fresh line from that corner rather than adding
	 * a fifth point to the rectangle -- see `closePath`.
	 *
	 * @param x Left edge, in the current coordinate system.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 */
	void rect(float x, float y, float width, float height);

	/**
	 * @brief Starts a new closed subpath outlining an axis-aligned rectangle with uniformly
	 * rounded corners, leaving whatever subpaths came before it (since the last `beginPath`) in
	 * the path.
	 *
	 * A smaller surface than the real API's `roundRect`, which accepts a different radius per
	 * corner (one to four values); this only takes one, applied to all four corners. Leaves a
	 * further new subpath open at the outline's first point, exactly as `rect` does.
	 *
	 * @param x Left edge, in the current coordinate system.
	 * @param y Top edge.
	 * @param width Rectangle width.
	 * @param height Rectangle height.
	 * @param radius Corner radius, clamped to `[0, min(width, height) / 2]` so opposite corners
	 * can't overlap.
	 */
	void roundRect(float x, float y, float width, float height, float radius);

	/**
	 * @brief Marks the current subpath as closed, so `stroke()` connects its last point back to its
	 * first, then starts a new subpath at that same first point. Has no effect on `fill()`, which
	 * always treats every subpath as closed.
	 *
	 * That second half matters as much as the first, and matches the real API: closing a subpath
	 * *finishes* it, so the next `lineTo`/`arc`/`quadraticCurveTo`/`bezierCurveTo` begins a new
	 * line from where the closed subpath started rather than appending a point to a shape that has
	 * already been sealed. `rect`/`roundRect`, which close their subpath themselves, leave the path
	 * in the same state for the same reason.
	 *
	 * A no-op on an empty path, matching the real API.
	 */
	void closePath();

	/**
	 * @brief Fills every subpath with the current fill color, in one draw call.
	 *
	 * Each subpath is triangulated by ear clipping (correct for any simple, non-self-intersecting
	 * contour, convex or not -- see the class documentation for the one case this still doesn't
	 * cover). Subpaths that nest according to `rule` are merged into a single outer-contour-plus-
	 * holes triangulation rather than each filling solid independently -- a subpath drawn inside
	 * another cuts a hole in it, or adds to it, depending on `rule` and their relative winding
	 * direction (see `FillRule`). A subpath holding fewer than 3 points contributes nothing. Does
	 * not clear the path, so a following `stroke()` can outline the same shape.
	 *
	 * @param rule Fill rule deciding which nested subpaths cut holes; `FillRule::NonZero` by
	 * default, matching the real API.
	 */
	void fill(FillRule rule = FillRule::NonZero);

	/**
	 * @brief Strokes every subpath with the current stroke color and line width, in one draw call.
	 *
	 * A subpath holding fewer than 2 points contributes nothing. Does not clear the path, so a
	 * following `fill()` can fill the same shape.
	 */
	void stroke();

	/**
	 * @brief Draws a texture at its native size.
	 *
	 * @param texture Texture to draw; a no-op if empty or invalid.
	 * @param dx Destination left edge, in the current coordinate system.
	 * @param dy Destination top edge.
	 */
	void drawImage(const std::shared_ptr<Texture2D>& texture, float dx, float dy);

	/**
	 * @brief Draws a texture scaled to a given size.
	 *
	 * @param texture Texture to draw; a no-op if empty or invalid.
	 * @param dx Destination left edge, in the current coordinate system.
	 * @param dy Destination top edge.
	 * @param dWidth Destination width.
	 * @param dHeight Destination height.
	 */
	void drawImage(const std::shared_ptr<Texture2D>& texture, float dx, float dy, float dWidth,
			float dHeight);

	/**
	 * @brief Draws a sub-rectangle of a texture, scaled to a given destination size.
	 *
	 * @param texture Texture to draw; a no-op if empty or invalid.
	 * @param sx Source left edge, in texels.
	 * @param sy Source top edge, in texels.
	 * @param sWidth Source width, in texels.
	 * @param sHeight Source height, in texels.
	 * @param dx Destination left edge, in the current coordinate system.
	 * @param dy Destination top edge.
	 * @param dWidth Destination width.
	 * @param dHeight Destination height.
	 */
	void drawImage(const std::shared_ptr<Texture2D>& texture, float sx, float sy, float sWidth,
			float sHeight, float dx, float dy, float dWidth, float dHeight);

	/**
	 * @brief Sets the font used by `fillText`/`measureText`.
	 *
	 * @param font New font; an empty or invalid pointer makes `fillText` draw nothing.
	 */
	void setFont(const std::shared_ptr<Font>& font);

	/**
	 * @brief Gets the current font.
	 *
	 * @return The font set by `setFont`, or an empty pointer if none was set.
	 */
	const std::shared_ptr<Font>& getFont() const;

	/**
	 * @brief Sets the character size used by `fillText`/`measureText`.
	 *
	 * @param size New character size, in pixels -- the same unit `Text::setCharacterSize` takes.
	 */
	void setCharacterSize(float size);

	/**
	 * @brief Gets the current character size.
	 *
	 * @return The character size set by `setCharacterSize`, in pixels; `30` by default, matching
	 * `Text`'s own default.
	 */
	float getCharacterSize() const;

	/**
	 * @brief Sets the horizontal alignment `fillText` places a string's `x` at.
	 *
	 * @param align New alignment; see `TextAlign`.
	 */
	void setTextAlign(TextAlign align);

	/**
	 * @brief Gets the current text alignment.
	 *
	 * @return The alignment set by `setTextAlign`, `TextAlign::Left` by default -- matching the
	 * real API's default `textAlign`.
	 */
	TextAlign getTextAlign() const;

	/**
	 * @brief Sets the vertical alignment `fillText` places a string's `y` at.
	 *
	 * @param baseline New baseline; see `TextBaseline`.
	 */
	void setTextBaseline(TextBaseline baseline);

	/**
	 * @brief Gets the current text baseline.
	 *
	 * @return The baseline set by `setTextBaseline`, `TextBaseline::Alphabetic` by default --
	 * matching the real API's default `textBaseline`.
	 */
	TextBaseline getTextBaseline() const;

	/**
	 * @brief Measurements of a string as `fillText` would lay it out, in the style of the real API's
	 * `TextMetrics` -- reduced to the one field almost every caller actually reads.
	 */
	struct TextMetrics {
		/** @brief The string's advance width, at the current font and character size. */
		float width = 0.0f;
	};

	/**
	 * @brief Draws a UTF-8 encoded string with the current fill color, font and character size.
	 *
	 * `(x, y)` is placed according to the current `setTextAlign`/`setTextBaseline` (left/alphabetic
	 * by default, the real API's own defaults). A no-op if no valid font is set. Unlike `Text`,
	 * which treats `'\n'` as a line break, this
	 * always lays the string out on one line, matching the real `fillText`: a caller wanting more
	 * than one line calls this once per line, at increasing `y`, the standard Canvas idiom.
	 *
	 * @param text UTF-8 encoded string to draw.
	 * @param x Anchor X coordinate, in the current coordinate system, positioned by `setTextAlign`.
	 * @param y Anchor Y coordinate, positioned by `setTextBaseline`.
	 */
	void fillText(const std::string& text, float x, float y);

	/**
	 * @brief Measures a UTF-8 encoded string at the current font and character size, without
	 * drawing it.
	 *
	 * @param text UTF-8 encoded string to measure.
	 * @return Its metrics; a zero width if no valid font is set.
	 */
	TextMetrics measureText(const std::string& text) const;

private:
	/**
	 * @brief One saved/current transform and style snapshot, pushed and popped by `save`/`restore`.
	 */
	struct State {
		Mat4 transform = Mat4::identity();
		Color fillColor = Color::BLACK;
		Color strokeColor = Color::BLACK;
		std::shared_ptr<CanvasGradient> fillGradient;
		std::shared_ptr<CanvasGradient> strokeGradient;
		float lineWidth = 1.0f;
		LineJoin lineJoin = LineJoin::Miter;
		LineCap lineCap = LineCap::Butt;
		float miterLimit = 10.0f;
		std::vector<float> lineDash;
		float lineDashOffset = 0.0f;
		float globalAlpha = 1.0f;
		CompositeOperation compositeOperation = CompositeOperation::SourceOver;
		bool antialiasingEnabled = true;
		std::shared_ptr<Font> font;
		float characterSize = 30.0f;
		TextAlign textAlign = TextAlign::Left;
		TextBaseline textBaseline = TextBaseline::Alphabetic;
	};

	/**
	 * @brief Gets the current state, always the last one on the stack.
	 *
	 * @return Reference to the current transform/style state.
	 */
	State& currentState();

	/**
	 * @brief Gets the current state, always the last one on the stack.
	 *
	 * @return Const reference to the current transform/style state.
	 */
	const State& currentState() const;

	/**
	 * @brief Scales a color's alpha channel by the current `globalAlpha`.
	 *
	 * The first of the two steps every source color in this class goes through; `blendReadyColor`
	 * (or, for a whole vertex run, `submitVertices`) is the second.
	 *
	 * @param color Color to adjust.
	 * @return The color with its alpha multiplied by `globalAlpha`.
	 */
	Color withAlpha(const Color& color) const;

	/**
	 * @brief Finishes an already-`withAlpha`'d color for the current `globalCompositeOperation`,
	 * premultiplying its RGB by its own alpha for the operations whose blend factors expect that.
	 *
	 * Four of the seven composite operations have no `SrcAlpha` blend factor left to spend on the
	 * source color, so an alpha that isn't folded in here is simply dropped -- a `Multiply` or
	 * `Screen` draw at `globalAlpha` `0.5` would otherwise land at full strength. The paths that
	 * hand `RenderWindow` a single fill color (`submitQuad`'s batched quad, `drawImage`'s tint,
	 * `fillText`'s) call this; the paths that build geometry let `submitVertices` do the same to
	 * the assembled run instead, which is also what gets the antialiasing feather's transparent
	 * edge right.
	 *
	 * @param color Color already scaled by `withAlpha`.
	 * @return The color as the current composite operation's blend factors expect it.
	 */
	Color blendReadyColor(const Color& color) const;

	/**
	 * @brief Submits a built triangle run through the current transform, composite operation and
	 * premultiplication -- the single exit every geometry-building draw path in this class takes.
	 *
	 * @param vertices Triangle-list vertices, colored as `withAlpha` left them; premultiplied in
	 * place when the current composite operation expects it (see `blendReadyColor`). A no-op if
	 * empty.
	 */
	void submitVertices(std::vector<Vertex>& vertices);

	/**
	 * @brief Fills an axis-aligned quad with a flat color or, if given, a gradient -- the shared
	 * step `fillRect` and `strokeRect`'s four border quads build on, so a gradient fill/stroke
	 * tessellates exactly the quad a flat one would have drawn with `RenderWindow::drawQuad`.
	 *
	 * The only draw path in this class that can stay *batched*: an unfeathered, ungradiented quad
	 * is one `RenderWindow::drawQuad` and joins the pending batch. As soon as it needs either, its
	 * two triangles are built into the same vertex run as the feather/mesh and submitted together,
	 * since `RenderWindow::drawPrimitives` ends the batch on its way in either way -- so the pair
	 * costs one draw call rather than a batch flush plus a primitive draw.
	 *
	 * @param topLeft Quad's top-left corner, in the current coordinate system.
	 * @param size Quad's width/height.
	 * @param flatColor Color to fill with when `gradient` is empty; ignored otherwise.
	 * @param gradient Gradient to fill with instead of `flatColor`, or an empty pointer for a flat
	 * fill.
	 */
	void submitQuad(const Vec2& topLeft, const Vec2& size, const Color& flatColor,
			const std::shared_ptr<CanvasGradient>& gradient);

	/**
	 * @brief Opens a new subpath at the point the just-closed subpath started from -- the shared
	 * step `closePath`, `rect` and `roundRect` all end on.
	 *
	 * See `closePath` for why a closed subpath must not stay the one further path commands extend.
	 * The single-point subpath this leaves behind costs nothing if the caller goes straight on to
	 * `beginPath`/`moveTo` or to a draw: `fill` ignores any subpath holding fewer than 3 points and
	 * `stroke` any holding fewer than 2, so it contributes no geometry until something extends it.
	 *
	 * A no-op if the path is empty or its last subpath holds no point.
	 */
	void startSubpathAfterClose();

	/**
	 * @brief One subpath of the current path: a run of local-space points started by `moveTo`/`rect`
	 * or (if the path was empty) `arc`/`lineTo`, and extended by further `lineTo`/`arc` calls.
	 */
	struct Subpath {
		std::vector<Vec2> points;
		bool closed = false;
	};

	RenderWindow& window;
	std::vector<State> stateStack;

	/* Every subpath started since the last beginPath(), in order; consumed by fill()/stroke(). See
	 * the class documentation's note on multiple subpaths. */
	std::vector<Subpath> subpaths;

	/* Triangle run under construction, reused across draws: fill(), stroke(), strokeRect() and
	 * submitQuad() each clear() it (never shrink it) on the way in and hand it to submitVertices on
	 * the way out, so a warm canvas builds its geometry without allocating per frame -- the same
	 * reason RenderWindow reserves its circleVertices member once instead of taking a local vector
	 * per call. One buffer is enough because none of those four paths runs inside another. */
	std::vector<Vertex> scratchVertices;

	/* fill()'s view of `subpaths`, reused for the same reason: one pointer per subpath, since the
	 * classification and triangulation it feeds only ever read the points. */
	std::vector<const std::vector<Vec2>*> scratchPathPoints;
};

} /* namespace gl2d */

#endif /* CANVAS_HPP_ */
