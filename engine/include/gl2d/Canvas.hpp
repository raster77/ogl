#ifndef CANVAS_HPP_
#define CANVAS_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/CanvasGradient.hpp"
#include "gl2d/CanvasPattern.hpp"
#include "gl2d/Color.hpp"
#include "gl2d/Font.hpp"
#include "gl2d/ImageData.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Path2D.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Texture.hpp"
#include "gl2d/Vertex.hpp"
#include "gl2d/View.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gl2d {

class RenderWindow;
class Shader;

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
 *   whatever ones `beginPath` hasn't discarded yet -- the same model a standalone `Path2D` builds
 *   its own subpaths with, and `fill(const Path2D&, FillRule)`/`stroke(const Path2D&)`/
 *   `clip(const Path2D&, FillRule)`/`isPointInPath(const Path2D&, float, float, FillRule)`/
 *   `isPointInStroke(const Path2D&, float, float)` read one the same way this class reads its own
 *   current path -- and `lineTo`/`arc` extend whichever subpath is current. `fill()`/`stroke()` each submit every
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
 * - **`strokeText` approximates an outline by dilation, not a true hollow stroke.** `Font` bakes
 *   glyphs into a coverage bitmap atlas (see `Font.hpp`) with no vector contour data behind it, so
 *   there is no boundary to trace a centered ring stroke along the way a real browser's
 *   vector-outline fonts allow -- `SdfText` (`setOutlineColor`/`setOutlineThickness`, from its
 *   signed distance field) is the engine's one source of a *true* hollow outline. `strokeText`
 *   instead redraws each glyph's own coverage quad, in the stroke color, at `STROKE_TEXT_SAMPLES`
 *   points around a circle of radius `lineWidth / 2` -- the same offset-blit trick bitmap-font
 *   renderers without vector outlines commonly use, sometimes called a "poor man's outline". The
 *   result is a glyph silhouette *dilated* outward by about half the line width, solid all the way
 *   through rather than hollow: calling `strokeText` alone paints a bold, rounded-edge blob in the
 *   stroke color, not a thin ring around a transparent interior. Calling it before `fillText` at the
 *   same position -- the common idiom, and the one this approximation is built for -- still gives
 *   the expected outlined-text look, since the dilated stroke silhouette is a strict superset of the
 *   fill glyph's own footprint and so peeks out from behind it on every side.
 * - **Gradients are per-vertex, not per-pixel; patterns are per-pixel.** `setFillGradient`/
 *   `setStrokeGradient` accept a `CanvasGradient` (linear or radial, from `createLinearGradient`/
 *   `createRadialGradient`), but `fillRect`/`strokeRect`/`fill`/`stroke` apply it by subdividing
 *   their geometry into a fine mesh and sampling the gradient once per mesh vertex, the same
 *   curve-as-polyline trade `arc` makes -- see `CanvasGradient`'s class documentation.
 *   `setFillPattern`/`setStrokePattern` accept a `CanvasPattern` (an image, from `createPattern`)
 *   instead, sampled by the GPU once per pixel like any textured draw -- no mesh, no faceting, at
 *   any tile size -- see `CanvasPattern`'s class documentation. `fillStyle`/`strokeStyle` is
 *   exactly one of a flat color, a gradient or a pattern at a time, matching the real API: setting
 *   any one of `setFillColor`/`setFillGradient`/`setFillPattern` clears whichever of the other two
 *   was set on that style (and the equivalent trio for stroke). `fillText` does not consult the
 *   gradient or pattern, only the flat fill color, and neither does `strokeText` for the stroke
 *   style -- a gradient or pattern set as the style shows through shapes but not text.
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
 *   `globalAlpha` and a translucent fill/stroke color behave as they should. A **texture** carrying
 *   its own per-texel alpha (`drawImage`, `fillText`'s glyph coverage, a `CanvasPattern`) is
 *   premultiplied too: those operations' `BlendMode` carries `premultiplyTexels`, which makes the
 *   default shader multiply each sampled texel's RGB by its alpha before the blend, so a
 *   transparent texel with white RGB contributes nothing.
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
 * - **A translucent stroke is blended once per pixel, a translucent fill's silhouette is not.**
 *   `stroke()` submits a triangle soup -- one quad per segment, a triangle closing each joint's
 *   inner side, the `lineJoin` geometry on its outer side, plus every feather band -- and around a
 *   joint those deliberately overlap. For a stroke where that shows (a color or `globalAlpha` below
 *   1, a gradient with a translucent stop, a pattern, or a composite operation other than
 *   `SourceOver`) the soup is drawn through the stencil buffer (`RenderWindow::drawTrianglesSingleCoverage`), so the first triangle over a pixel
 *   wins it and the others are rejected, as the real API's single-shape composite would give. It
 *   costs a second, colorless draw call of the same triangles, and on a target without a stencil
 *   buffer (a `RenderTexture` built with `withStencil = false`) it degrades to the overlapping
 *   draw. An opaque `SourceOver` stroke -- the common case -- takes the plain path. Dilated text
 *   (`strokeText`, text shadows) follows the same rule, through a shader keeping the largest
 *   coverage; where two neighbouring glyphs' dilations meet, the first one drawn wins the pixel.
 *   A translucent *fill* is
 *   unaffected by this: its feather band still lays a slightly darker silhouette around it.
 * - **Still no filters, `arcTo`, or `transform(...)`.** A filter would need `PostProcessChain` wired
 *   into a per-draw-call pass this immediate pipeline has nowhere to insert; `arcTo`'s tangent-arc
 *   corner can always be spelled out with `lineTo`/`arc` by hand; `transform(...)` would multiply
 *   into the current matrix rather than replace it, which `translate`/`rotate`/`scale` already give
 *   incrementally. A pattern's image tiles at its native size and orientation only -- no equivalent
 *   of the real API's `CanvasPattern::setTransform`.
 * - **Shadows are a flat-colored, feathered echo of the same geometry, not a true blur.**
 *   `setShadowColor`/`setShadowBlur`/`setShadowOffsetX`/`setShadowOffsetY` draw one extra pass
 *   before every `fillRect`/`strokeRect`/`fill`/`stroke`/`drawImage`/`fillText`/`strokeText`,
 *   offset by `(shadowOffsetX, shadowOffsetY)` and colored `shadowColor` (scaled by `globalAlpha`,
 *   like every other color in this class) -- skipped outright whenever `shadowColor`'s alpha is
 *   `0`, the real API's own "no shadow" condition. Blur reuses the antialiasing feather machinery
 *   (`appendPolygonAntialiasing`/`buildStrokeVertices`'s `featherWidth`) at `shadowBlur` pixels
 *   instead of the fixed 1px AA band, so it fades outward from the shape's boundary in a straight
 *   ramp rather than a Gaussian -- soft-looking for a small blur, visibly conical for a large one.
 *   `drawImage`'s shadow is its destination rectangle's silhouette, not the source image's own
 *   alpha channel (a texture's per-pixel alpha would need a shader that discards its RGB, which
 *   this flat-color vertex pipeline has no pass for), so a transparent hole inside a PNG still
 *   casts a solid rectangular shadow. `fillText`/`strokeText`'s shadow instead reuses `strokeText`'s
 *   own per-glyph dilation trick (see below): each glyph's coverage quad is redrawn in
 *   `shadowColor` at `STROKE_TEXT_SAMPLES` points around a circle of radius `shadowBlur / 2` (plus
 *   `lineWidth / 2` for `strokeText`, so the shadow dilates outward from the already-dilated stroke
 *   silhouette rather than the bare glyph) instead of a smooth falloff. A gradient- or
 *   pattern-filled/stroked shape casts a flat `shadowColor` shadow, not one shaped like its own
 *   gradient/pattern alpha.
 * - **`clip()` is exact**, not a bounding-box approximation -- a circle really does clip to a circle,
 *   and a ring's hole really does block a fill from showing through inside it. On top of the
 *   `RenderWindow::setScissor` bounding-box rectangle it always kept as a cheap fast-reject, the
 *   path's own triangulated shape is rasterized into the active render target's stencil buffer (see
 *   `RenderWindow::beginClipMaskBuild`/`addClipMaskLayer`/`endClipMaskBuild`) and every draw
 *   afterward is stencil-tested against it. Nested `save()`/`clip()`/`restore()` composes correctly
 *   -- each `clip()` intersects with whatever clip(s) were already active, and a sibling
 *   `save()`/`clip()`/`restore()` block never sees another one's leftover stencil writes -- because
 *   the whole chain of ancestor clip shapes is rebuilt from a cleared buffer on every `clip()`/
 *   `restore()` call rather than patched incrementally (see `Canvas::rebuildClipMask`), each layer
 *   through the view and on the render target of its own `clip()` call. A clip lasts until
 *   `restore()`, across `RenderWindow::clear` too: the next `Canvas` draw rebuilds the mask the
 *   clear wiped (draws made directly on the `RenderWindow` in between are not clipped). Two real
 *   gaps remain: the clip edge itself is not antialiased (a binary stencil test has no notion of a
 *   partially-covered pixel, unlike every other boundary this class draws), and, like
 *   `RenderWindow::setScissor` already was, this is window-global GL state, not scoped to this
 *   `Canvas` -- it affects anything else drawn to the same render target while it's active, and a
 *   stencil/scissor state set directly on `RenderWindow`, outside any `Canvas`, is not preserved
 *   across a `restore()` past whatever changed it. `save()`/`restore()` capture and restore the
 *   active clip like any other style property, each `restore()` reverting to whatever the popped-to
 *   state had.
 * - **`getImageData`/`putImageData` read and write raw device pixels**, in the framebuffer
 *   pixel space `RenderWindow::setScissor`'s rectangle already uses (top-left origin, Y down) --
 *   not the coordinate system every other method on this class reads through, which is first the
 *   current transform and, underneath that, whichever `View` the target `RenderWindow` has active.
 *   That matches the real API's own contract for both methods (unaffected by the canvas's current
 *   transformation matrix, clip region or compositing), generalized one step further here: a
 *   `Canvas` sits on top of a `RenderWindow`, which has a notion of a camera the real API doesn't,
 *   so "raw pixels" means bypassing that too, not just this class's own transform stack. Implemented
 *   as `RenderWindow::readPixels`/`RenderWindow::writePixels` -- a `glReadPixels` and a
 *   `glBlitFramebuffer` from a throwaway texture, respectively, neither going through the ordinary
 *   quad/vertex pipeline every drawing method in this class (`drawImage` included) submits through,
 *   since that pipeline is exactly the thing being bypassed. `putImageData` is a true overwrite, not
 *   a blend: drawing an opaque image with `drawImage` first, then reading it back with
 *   `getImageData`, round-trips exactly, without `globalAlpha` or `globalCompositeOperation` ever
 *   entering into it, matching `putImageData`'s own "no compositing" contract in the real API. A
 *   rectangle only partly inside the target's own bounds reads/writes just its in-bounds part
 *   (transparent black for the rest of a `getImageData` read, since `ImageData` starts zeroed --
 *   see its class documentation); there is no dirty-rectangle overload of `putImageData`, only the
 *   real API's simpler three-argument one that writes an `ImageData` in full.
 * - **`rotate` takes radians**, not degrees -- the one place this engine departs from
 *   `Transformable::rotate`'s degrees, to match the real API's `ctx.rotate(radians)` exactly.
 * - **A `Canvas` holds a reference to its `RenderWindow`**, so it must be destroyed before the
 *   window (declare it after the window) and cannot be copy- or move-assigned.
 */
class GL2D_API Canvas {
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

	Canvas(const Canvas&) = delete;
	Canvas& operator=(const Canvas&) = delete;

	/**
	 * @brief Pushes a copy of the current transform and style state onto an internal stack.
	 *
	 * The counterpart of `restore()`. Does not affect the current path. The stack is capped at 1024
	 * levels, so a `save()` never matched by a `restore()` in a render loop cannot grow memory
	 * without bound: past the cap the call is only counted, and the matching `restore()` calls
	 * consume that count before popping anything.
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
	 * @brief Sets the color used by `fillRect`/`fill`, and clears any gradient/pattern set by
	 * `setFillGradient`/`setFillPattern` -- matching the real API's single `fillStyle` property
	 * being exactly one of a flat color, a gradient or a pattern, never more than one.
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
	 * @brief Sets the color used by `strokeRect`/`stroke`, and clears any gradient/pattern set by
	 * `setStrokeGradient`/`setStrokePattern` -- see `setFillColor`'s note on `setFillGradient`.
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
	 * @brief Sets the gradient used by `fillRect`/`fill` instead of the flat fill color, and clears
	 * any pattern set by `setFillPattern`.
	 *
	 * @param gradient New fill gradient; an empty pointer reverts to the flat color set by
	 * `setFillColor` (also cleared implicitly by calling `setFillColor` again).
	 */
	void setFillGradient(const std::shared_ptr<CanvasGradient>& gradient);

	/**
	 * @brief Gets the current fill gradient.
	 *
	 * @return The gradient set by `setFillGradient`, or an empty pointer if the fill style is a
	 * flat color or a pattern.
	 */
	const std::shared_ptr<CanvasGradient>& getFillGradient() const;

	/**
	 * @brief Sets the gradient used by `strokeRect`/`stroke` instead of the flat stroke color, and
	 * clears any pattern set by `setStrokePattern`.
	 *
	 * @param gradient New stroke gradient; an empty pointer reverts to the flat color set by
	 * `setStrokeColor` (also cleared implicitly by calling `setStrokeColor` again).
	 */
	void setStrokeGradient(const std::shared_ptr<CanvasGradient>& gradient);

	/**
	 * @brief Gets the current stroke gradient.
	 *
	 * @return The gradient set by `setStrokeGradient`, or an empty pointer if the stroke style is
	 * a flat color or a pattern.
	 */
	const std::shared_ptr<CanvasGradient>& getStrokeGradient() const;

	/**
	 * @brief Builds a pattern from an image, in the style of the real API's `createPattern`, for use
	 * with `setFillPattern`/`setStrokePattern`.
	 *
	 * @param texture Image to tile; an empty or invalid pointer makes a fill/stroke drawn with the
	 * resulting pattern a no-op, matching `drawImage`'s own handling of one.
	 * @param repetition How the image tiles beyond its own bounds; see `PatternRepetition`.
	 * @return The new pattern.
	 */
	std::shared_ptr<CanvasPattern> createPattern(const std::shared_ptr<Texture2D>& texture,
			PatternRepetition repetition = PatternRepetition::Repeat);

	/**
	 * @brief Sets the pattern used by `fillRect`/`fill` instead of the flat fill color or gradient.
	 *
	 * @param pattern New fill pattern; an empty pointer reverts to whatever `setFillColor`/
	 * `setFillGradient` last set (also cleared implicitly by calling either of those again).
	 */
	void setFillPattern(const std::shared_ptr<CanvasPattern>& pattern);

	/**
	 * @brief Gets the current fill pattern.
	 *
	 * @return The pattern set by `setFillPattern`, or an empty pointer if the fill style is a flat
	 * color or a gradient.
	 */
	const std::shared_ptr<CanvasPattern>& getFillPattern() const;

	/**
	 * @brief Sets the pattern used by `strokeRect`/`stroke` instead of the flat stroke color or
	 * gradient.
	 *
	 * @param pattern New stroke pattern; an empty pointer reverts to whatever `setStrokeColor`/
	 * `setStrokeGradient` last set (also cleared implicitly by calling either of those again).
	 */
	void setStrokePattern(const std::shared_ptr<CanvasPattern>& pattern);

	/**
	 * @brief Gets the current stroke pattern.
	 *
	 * @return The pattern set by `setStrokePattern`, or an empty pointer if the stroke style is a
	 * flat color or a gradient.
	 */
	const std::shared_ptr<CanvasPattern>& getStrokePattern() const;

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
	 * @brief Sets the color every `fill`/`stroke`/`drawImage`/`fillText`/`strokeText` draws a
	 * shadow with, in the style of the real API's `shadowColor`.
	 *
	 * A shadow is only ever drawn while this color's alpha is non-zero -- the real API's own
	 * condition for whether a shadow appears at all, regardless of `shadowBlur`/`shadowOffsetX`/
	 * `shadowOffsetY`. See the class documentation for how this engine approximates a shadow.
	 *
	 * @param color New shadow color.
	 */
	void setShadowColor(const Color& color);

	/**
	 * @brief Gets the current shadow color.
	 *
	 * @return The color set by `setShadowColor`, transparent black by default (matching the real
	 * API's default `shadowColor`, and meaning "no shadow").
	 */
	const Color& getShadowColor() const;

	/**
	 * @brief Sets how far a shadow's boundary is feathered outward, in device pixels, in the style
	 * of the real API's `shadowBlur`.
	 *
	 * Unlike a true Gaussian blur, this is a straight alpha ramp reusing the antialiasing feather
	 * machinery -- see the class documentation.
	 *
	 * @param blur New blur radius in pixels, clamped to at least 0 -- the same clamped-rather-than-
	 * ignored treatment `setLineWidth`/`setMiterLimit` already give an out-of-range setter in this
	 * class.
	 */
	void setShadowBlur(float blur);

	/**
	 * @brief Gets the current shadow blur radius.
	 *
	 * @return The value set by `setShadowBlur`, in pixels; `0` by default.
	 */
	float getShadowBlur() const;

	/**
	 * @brief Sets a shadow's horizontal offset from the shape that casts it, in the style of the
	 * real API's `shadowOffsetX`.
	 *
	 * @param offset New offset, in the current coordinate system's units; may be negative.
	 */
	void setShadowOffsetX(float offset);

	/**
	 * @brief Gets the current shadow horizontal offset.
	 *
	 * @return The value set by `setShadowOffsetX`, `0` by default.
	 */
	float getShadowOffsetX() const;

	/**
	 * @brief Sets a shadow's vertical offset from the shape that casts it, in the style of the real
	 * API's `shadowOffsetY`.
	 *
	 * @param offset New offset, in the current coordinate system's units; may be negative.
	 */
	void setShadowOffsetY(float offset);

	/**
	 * @brief Gets the current shadow vertical offset.
	 *
	 * @return The value set by `setShadowOffsetY`, `0` by default.
	 */
	float getShadowOffsetY() const;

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
	 * @brief Intersects the current clipping region with the current path, in the style of the real
	 * API's `clip()`.
	 *
	 * Exact, not a bounding-box approximation: on top of the bounding-box scissor rectangle this
	 * always kept (a cheap fast-reject, still applied first), a second, pixel-accurate mask of the
	 * path's own triangulated shape is rasterized into the active render target's stencil buffer
	 * (see `RenderWindow::beginClipMaskBuild`) and every draw afterwards -- through this `Canvas` or
	 * any other drawing into the same target -- is stencil-tested against it, the same "global GL
	 * state, not scoped to this `Canvas`" caveat `RenderWindow::setScissor` already carries. Nested
	 * `save()`/`clip()`/`restore()` composes correctly (each `clip()` intersects with whatever
	 * clip(s) were already active, and `restore()` reverts exactly to what a popped-to state had,
	 * with no cross-talk between sibling `save()`/`clip()`/`restore()` blocks) because the mask is
	 * rebuilt from scratch -- the whole chain of ancestor clip shapes, root to leaf -- on every
	 * `clip()` and `restore()` call, rather than incrementally patched; see `Canvas::rebuildClipMask`.
	 * The clip edge itself is not antialiased, unlike every other boundary this class draws (a
	 * binary stencil test has no notion of a partially-covered pixel).
	 *
	 * Like `fill()`/`stroke()`, reads the current path without clearing it, and reads it in the
	 * current transform at the time of the call, exactly as `fill()`/`stroke()` do. Captured and
	 * restored by `save()`/`restore()` like any other style property, so a `clip()` inside a
	 * `save()`/`restore()` pair only narrows drawing until the matching `restore()`. An empty path
	 * clips to an empty (zero-size) region, matching the real API's own "clip to nothing" behavior
	 * for `clip()` called with no path.
	 *
	 * @param rule Fill rule deciding which nested subpaths cut a hole in the clip region (the same
	 * choice `fill()`'s `rule` makes for which pixels get painted); `FillRule::NonZero` by default,
	 * matching the real API.
	 */
	void clip(FillRule rule = FillRule::NonZero);

	/**
	 * @brief Intersects the current clipping region with an external `Path2D`, instead of this
	 * `Canvas`'s own current path -- otherwise identical to `clip()`, including how it reads
	 * `path` through this `Canvas`'s current transform at the time of the call (see `Path2D`'s class
	 * documentation).
	 *
	 * @param path Path to clip to.
	 * @param rule Fill rule, as `clip()`'s.
	 */
	void clip(const Path2D& path, FillRule rule = FillRule::NonZero);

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
	 * @brief Fills an external `Path2D` with the current fill color, instead of this `Canvas`'s own
	 * current path -- otherwise identical to `fill()`, including how it reads `path` through this
	 * `Canvas`'s current transform and current fill style at the time of the call.
	 *
	 * @param path Path to fill.
	 * @param rule Fill rule, as `fill()`'s.
	 */
	void fill(const Path2D& path, FillRule rule = FillRule::NonZero);

	/**
	 * @brief Strokes every subpath with the current stroke color and line width, in one draw call.
	 *
	 * A subpath holding fewer than 2 points contributes nothing. Does not clear the path, so a
	 * following `fill()` can fill the same shape.
	 */
	void stroke();

	/**
	 * @brief Strokes an external `Path2D` with the current stroke color and line width, instead of
	 * this `Canvas`'s own current path -- otherwise identical to `stroke()`, including how it reads
	 * `path` through this `Canvas`'s current transform and current stroke style at the time of the
	 * call.
	 *
	 * @param path Path to stroke.
	 */
	void stroke(const Path2D& path);

	/**
	 * @brief Tests whether a point falls inside the current path, in the style of the real API's
	 * `isPointInPath`.
	 *
	 * `(x, y)` is read in the same coordinate system `fill()` reads the path itself through: the
	 * path's local-space points are transformed by the current transform at the time of this call,
	 * and compared against `(x, y)` as given -- so a point already expressed in the current
	 * transform's space (e.g. the same `(x, y)` a hit-tested `fillRect` was just drawn with) tests
	 * correctly. The test itself is a standard signed-winding-number accumulation across every edge
	 * of every subpath combined (not `classifySubpathsForFill`'s per-subpath hole classification,
	 * which solves the different problem of picking a triangulation) -- `rule` then reads that
	 * winding number the same way `fill()`'s does: `FillRule::EvenOdd` tests the total crossing
	 * count's parity, `FillRule::NonZero` tests the signed winding number against zero.
	 *
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @param rule Fill rule; `FillRule::NonZero` by default, matching the real API.
	 * @return `true` if the point falls inside the path under `rule`.
	 */
	bool isPointInPath(float x, float y, FillRule rule = FillRule::NonZero) const;

	/**
	 * @brief Tests whether a point falls inside an external `Path2D`, instead of this `Canvas`'s own
	 * current path -- otherwise identical to `isPointInPath(float, float, FillRule)`, including how
	 * it reads `path` through this `Canvas`'s current transform.
	 *
	 * @param path Path to test against.
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @param rule Fill rule, as the other overload's.
	 * @return `true` if the point falls inside `path` under `rule`.
	 */
	bool isPointInPath(const Path2D& path, float x, float y, FillRule rule = FillRule::NonZero) const;

	/**
	 * @brief Tests whether a point falls within the current path's stroked outline at the current
	 * line width, in the style of the real API's `isPointInStroke`.
	 *
	 * The point is tested against the same geometry `stroke()` draws (without the antialiasing
	 * feather), so the current `lineCap`, `lineJoin`, `miterLimit` and `lineDash` all count: a point
	 * past the end of a `Butt` stroke, or in a gap between dashes, is outside. `(x, y)` is read in
	 * the same coordinate system `isPointInPath`'s is. `false` if the current line width is `0`.
	 * Rebuilds the stroke geometry on every call, so it is meant for occasional hit-tests rather than
	 * one per pixel.
	 *
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @return `true` if the point falls inside the stroked outline.
	 */
	bool isPointInStroke(float x, float y) const;

	/**
	 * @brief Tests whether a point falls within an external `Path2D`'s stroked outline at the
	 * current line width, instead of this `Canvas`'s own current path -- otherwise identical to
	 * `isPointInStroke(float, float)`, including how it reads `path` through this `Canvas`'s current
	 * transform.
	 *
	 * @param path Path to test against.
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @return `true` if the point falls inside `path`'s stroked outline.
	 */
	bool isPointInStroke(const Path2D& path, float x, float y) const;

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
	 * @brief Draws a UTF-8 encoded string's outline with the current stroke color, line width, font
	 * and character size, in the style of the real API's `strokeText` -- see the class
	 * documentation for how this differs from a real vector-font stroke: it dilates each glyph's own
	 * coverage quad outward rather than tracing a hollow ring, so the usual idiom is to call this
	 * before `fillText` at the same `(x, y)`, not on its own.
	 *
	 * `(x, y)` is positioned by `setTextAlign`/`setTextBaseline` exactly as `fillText` positions it,
	 * from the same one-line, no-`'\n'`-handling layout `measureText` predicts. A no-op if no valid
	 * font is set, or if the current line width is `0` (see `setLineWidth`).
	 *
	 * @param text UTF-8 encoded string to draw.
	 * @param x Anchor X coordinate, in the current coordinate system, positioned by `setTextAlign`.
	 * @param y Anchor Y coordinate, positioned by `setTextBaseline`.
	 */
	void strokeText(const std::string& text, float x, float y);

	/**
	 * @brief Measures a UTF-8 encoded string at the current font and character size, without
	 * drawing it.
	 *
	 * @param text UTF-8 encoded string to measure.
	 * @return Its metrics; a zero width if no valid font is set.
	 */
	TextMetrics measureText(const std::string& text) const;

	/**
	 * @brief Measures an already-decoded string at the current font and character size, without
	 * drawing it.
	 *
	 * Same layout as `measureText(const std::string&)`, without paying for a UTF-8 decode this
	 * caller has already done -- `fillText`/`strokeText` decode `text` once and reuse the result for
	 * this, their shadow pass and their main pass, rather than the up-to-three separate decodes a
	 * naive implementation makes per call, per frame.
	 *
	 * @param codepoints Codepoints to measure, in order.
	 * @return Its metrics; a zero width if no valid font is set.
	 */
	TextMetrics measureText(const std::u32string& codepoints) const;

	/**
	 * @brief Allocates a fully transparent pixel buffer, in the style of the real API's
	 * `createImageData`.
	 *
	 * Independent of this canvas's transform, `View` or render target -- it does no reading at
	 * all, just an allocation, the same way `new ImageData(width, height)` in the real API needs no
	 * canvas to call it on. Provided on `Canvas` anyway, matching the real API's own
	 * `CanvasRenderingContext2D::createImageData`, and for symmetry with `getImageData`/
	 * `putImageData`.
	 *
	 * @param width Buffer width, in pixels; negative is clamped to 0 (see `ImageData`'s
	 * constructor).
	 * @param height Buffer height, in pixels; clamped the same way.
	 * @return The new buffer, filled with transparent black.
	 */
	ImageData createImageData(int width, int height) const;

	/**
	 * @brief Reads a rectangle of raw pixels back from this canvas's render target, in the style of
	 * the real API's `getImageData`.
	 *
	 * Unlike every other coordinate this class takes, `(x, y, width, height)` are read in device
	 * pixels of the active render target -- top-left origin, Y down -- ignoring the current
	 * transform and the target `RenderWindow`'s active `View` entirely; see the class
	 * documentation's note on this method for why, and for how it differs from the real API's own
	 * (camera-less) notion of "raw pixels". Flushes any pending batched geometry first, so a read
	 * immediately after a `fill()`/`fillRect()`/... call sees it.
	 *
	 * A negative `width`/`height` is normalized the way the real API's own `getImageData` is: shift
	 * `x`/`y` to the rectangle's actual left/top edge first, then take the absolute size, so the
	 * returned buffer's top-left corner is always unambiguous. Whatever part of the (normalized)
	 * rectangle falls outside the render target reads as transparent black, matching the real API.
	 *
	 * @param x Rectangle left edge, in device pixels of the active render target; may end up
	 * shifted by a negative `width`.
	 * @param y Rectangle top edge; may end up shifted by a negative `height`.
	 * @param width Rectangle width; a negative value is normalized as described above.
	 * @param height Rectangle height; a negative value is normalized as described above.
	 * @return The pixel data, sized to the normalized rectangle.
	 */
	ImageData getImageData(int x, int y, int width, int height);

	/**
	 * @brief Writes a rectangle of raw pixels directly onto this canvas's render target, in the
	 * style of the real API's `putImageData`.
	 *
	 * An unconditional overwrite: bypasses `fillStyle`/`strokeStyle`, `globalAlpha`,
	 * `globalCompositeOperation`, the current transform, the active `View` and any clip entirely,
	 * matching the real API's own "no compositing" contract for `putImageData` -- see the class
	 * documentation's note on this method. `(x, y)` is read the same device-pixel way
	 * `getImageData`'s rectangle is. Flushes any pending batched geometry first, so this lands at
	 * the right point in draw order relative to whatever was drawn before it.
	 *
	 * Whatever part of `imageData` would land outside the render target's own bounds is simply not
	 * written, the same clamping `getImageData` applies on the way in. No-op if `imageData` is
	 * empty (`getWidth()`/`getHeight()` either `0`).
	 *
	 * @param imageData Pixel data to write, in full -- unlike the real API, there is no
	 * dirty-rectangle overload restricting the write to a sub-rectangle of it.
	 * @param x Destination left edge, in device pixels of the active render target.
	 * @param y Destination top edge.
	 */
	void putImageData(const ImageData& imageData, int x, int y);

private:
	/* Forward-declared so State::clipMask below can reference it before its full definition further
	 * down this private section (next to applyClip/rebuildClipMask, the code that actually builds
	 * and walks it) -- a std::shared_ptr only ever needs the pointee complete at the point it's
	 * dereferenced, not where the member is declared. */
	struct ClipMaskLayer;

	/**
	 * @brief One saved/current transform and style snapshot, pushed and popped by `save`/`restore`.
	 */
	struct State {
		Mat4 transform = Mat4::identity();
		Color fillColor = Color::BLACK;
		Color strokeColor = Color::BLACK;
		std::shared_ptr<CanvasGradient> fillGradient;
		std::shared_ptr<CanvasGradient> strokeGradient;
		std::shared_ptr<CanvasPattern> fillPattern;
		std::shared_ptr<CanvasPattern> strokePattern;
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
		Color shadowColor = Color::NO_COLOR;
		float shadowBlur = 0.0f;
		float shadowOffsetX = 0.0f;
		float shadowOffsetY = 0.0f;
		/* Window pixel-space rectangle, in the same coordinate convention RenderWindow::setScissor
		 * takes; empty optional means no clip active -- see Canvas::clip's class documentation note. */
		std::optional<IntRect> clipRect;

		/* Chain of exact-shape clip layers (see ClipMaskLayer), leaf first via ClipMaskLayer::parent;
		 * an empty pointer means no exact-shape clip active. Rebuilt into window's stencil buffer by
		 * Canvas::rebuildClipMask whenever clip() or restore() changes which chain is current. */
		std::shared_ptr<const ClipMaskLayer> clipMask;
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
	 * @param singleCoverage `true` to blend each pixel once however many triangles overlap it (see
	 * `RenderWindow::drawTrianglesSingleCoverage`) -- what a translucent stroke needs. The run is
	 * reordered so the solid triangles come before the feather ones.
	 */
	void submitVertices(std::vector<Vertex>& vertices, bool singleCoverage = false);

	/**
	 * @brief Same as `submitVertices(std::vector<Vertex>&)`, but through an explicit transform
	 * instead of `currentState().transform` -- what every shadow pass uses to draw through
	 * `shadowTransform()` (the current transform plus the shadow offset) while the real draw right
	 * after it still uses the plain current transform.
	 *
	 * @param vertices Triangle-list vertices, as the single-argument overload takes them.
	 * @param transform Local-to-world transform to draw through, in place of `currentState().transform`.
	 * @param singleCoverage As in the other overload.
	 */
	void submitVertices(std::vector<Vertex>& vertices, const Mat4& transform,
			bool singleCoverage = false);

	/**
	 * @brief Submits a built triangle run the same way `submitVertices` does, but sampled from a
	 * pattern's texture instead of colored per vertex -- the pattern counterpart every `fill()`/
	 * `stroke()`/`submitQuad` path with an active pattern takes instead of `submitVertices`.
	 *
	 * `vertices` is expected to already hold the geometry a flat white fill at the current
	 * `globalAlpha` would have built (feather included, faded to zero alpha at its outer edge) --
	 * every caller builds it by passing `withAlpha(Color::WHITE)` and a null gradient through the
	 * same triangulation/stroking/feathering helpers a flat fill uses, since a pattern's per-pixel
	 * texture sample takes the place a flat fill's vertex color would otherwise fill. This function
	 * fills in each vertex's `texCoord` from its own local position (`CanvasPattern::texCoordAt`)
	 * before handing the run to `RenderWindow::drawPrimitives` along with the pattern's texture.
	 *
	 * @param vertices Triangle-list vertices, positioned as the fill/stroke geometry demands and
	 * colored white at the current `globalAlpha` (zero alpha at a feathered outer edge);
	 * overwritten in place with each vertex's pattern texture coordinate, and premultiplied when
	 * the current composite operation expects it. A no-op if empty.
	 * @param pattern Pattern to sample; a no-op if its texture is empty or invalid.
	 * @param singleCoverage As in `submitVertices`.
	 */
	void submitPatternVertices(std::vector<Vertex>& vertices, const CanvasPattern& pattern,
			bool singleCoverage = false);

	/**
	 * @brief Fills an axis-aligned quad with a flat color, or if given a gradient or a pattern --
	 * the shared step `fillRect` and `strokeRect`'s four border quads build on, so a gradient/
	 * pattern fill/stroke tessellates exactly the quad a flat one would have drawn with
	 * `RenderWindow::drawQuad`.
	 *
	 * The only draw path in this class that can stay *batched*: an unfeathered quad with neither a
	 * gradient nor a feather is one `RenderWindow::drawQuad` and joins the pending batch -- true of
	 * a pattern fill too, since a pattern needs no extra mesh the way a gradient does (see
	 * `CanvasPattern`'s class documentation), only real texture coordinates on the quad's own two
	 * triangles. A gradient, or any feathered quad, instead has its triangles built into the same
	 * vertex run as the feather/mesh and submitted together, since `RenderWindow::drawPrimitives`
	 * ends the batch on its way in either way -- so the pair costs one draw call rather than a batch
	 * flush plus a primitive draw.
	 *
	 * @param topLeft Quad's top-left corner, in the current coordinate system.
	 * @param size Quad's width/height.
	 * @param flatColor Color to fill with when neither `gradient` nor `pattern` is given; ignored
	 * otherwise.
	 * @param gradient Gradient to fill with instead of `flatColor`, or an empty pointer; ignored
	 * when `pattern` is given.
	 * @param pattern Pattern to fill with instead of `flatColor`/`gradient`, or an empty pointer for
	 * a flat/gradient fill.
	 */
	void submitQuad(const Vec2& topLeft, const Vec2& size, const Color& flatColor,
			const std::shared_ptr<CanvasGradient>& gradient,
			const std::shared_ptr<CanvasPattern>& pattern);

	/**
	 * @brief Tells whether a shadow pass is worth drawing at all.
	 *
	 * @return `true` if the current shadow color's alpha is non-zero -- the real API's own
	 * condition for a shadow to appear, independent of `shadowBlur`/`shadowOffsetX`/
	 * `shadowOffsetY`.
	 */
	bool shadowIsVisible() const;

	/**
	 * @brief Gets the current shadow color scaled by `globalAlpha`, the shadow counterpart of
	 * `withAlpha` for `fillColor`/`strokeColor`.
	 *
	 * @return `shadowColor` with its alpha multiplied by `globalAlpha`. Not yet premultiplied for
	 * the current composite operation -- callers that submit through `submitVertices` get that for
	 * free, callers that call `RenderWindow::drawQuad` directly (the glyph-dilation shadow paths)
	 * must still route it through `blendReadyColor` themselves, exactly as `fillColor`/`strokeColor`
	 * already do.
	 */
	Color shadowDrawColor() const;

	/**
	 * @brief Converts the current `shadowBlur`, in device pixels, into local units, and folds in
	 * the ordinary antialiasing feather when it's enabled -- the feather width a shadow pass builds
	 * its geometry with.
	 *
	 * @return Feather width in local units, at least the antialiasing feather's own width whenever
	 * `isAntialiasingEnabled()` is true, so a `shadowBlur` of `0` still gets a soft (not jagged)
	 * edge under antialiasing, matching every other boundary this class draws.
	 */
	float shadowFeatherWidth() const;

	/**
	 * @brief Gets the transform a shadow pass draws through: the current transform translated by
	 * `(shadowOffsetX, shadowOffsetY)` in local space.
	 *
	 * @return The shadow's local-to-world transform.
	 */
	Mat4 shadowTransform() const;

	/**
	 * @brief Draws a flat-colored, feathered shadow quad -- the shadow counterpart of `submitQuad`
	 * used by `fillRect` and every `drawImage` overload, which all cast a shadow shaped like their
	 * own destination rectangle (see the class documentation's note on `drawImage`'s shadow).
	 *
	 * @param topLeft Quad's top-left corner, in the current coordinate system (before the shadow
	 * offset, which this applies itself via `shadowTransform`).
	 * @param size Quad's width/height.
	 */
	void submitShadowQuad(const Vec2& topLeft, const Vec2& size);

	/**
	 * @brief Appends a flat-`shadowColor`, feathered stroke run for one polyline to a vertex list --
	 * the shadow counterpart of `buildStrokeVertices`'s dash-or-not call pattern, shared by
	 * `strokeRect` and `stroke`, which each accumulate every subpath's shadow into one buffer before
	 * a single `submitVertices` call, the same batching their real stroke already does.
	 *
	 * @param points Polyline points, in the current coordinate system (before the shadow offset).
	 * @param closed `true` to also stroke the closing segment back to the first point.
	 * @param halfWidth Half the current line width.
	 * @param out Destination vector the shadow's triangles are appended to.
	 */
	void appendShadowStrokeVertices(const std::vector<Vec2>& points, bool closed, float halfWidth,
			std::vector<Vertex>& out) const;

	/**
	 * @brief Draws a string's glyph quads, either once each (`radius <= 0`) or dilated by `radius`
	 * -- the shared building block of `fillText`, `strokeText` and their shadow passes.
	 *
	 * An opaque `SourceOver` dilation is `STROKE_TEXT_SAMPLES` batched quads per glyph. Those quads
	 * overlap, so a translucent color or another composite operation goes through a shader that keeps
	 * the largest of the samples instead, drawn with single coverage per pixel.
	 *
	 * @param codepoints String to draw; codepoints without a glyph are skipped.
	 * @param origin Pen start on the baseline, before `transform`.
	 * @param scale Ratio of the character size to the font's baked size.
	 * @param radius Dilation radius, in local units.
	 * @param color Tint color, already `blendReadyColor`'d by the caller.
	 * @param transform Local-to-world transform the glyphs draw through.
	 */
	void drawGlyphRun(const std::u32string& codepoints, const Vec2& origin, float scale, float radius,
			const Color& color, const Mat4& transform);

	/**
	 * @brief Rebuilds the clip mask if a `clear()` wiped it since it was built: the clip lasts until
	 * `restore()`. Called by every drawing method.
	 */
	void restoreClipAfterClear();

	/**
	 * @brief Applies (or lifts) `currentState().clipRect` on `window`, in the style of
	 * `RenderWindow::setScissor`/`resetScissor` -- the shared step `clip()` and `restore()` both
	 * call, since either one can change which clip rectangle (if any) is now current.
	 */
	void applyClip();

	/**
	 * @brief Rebuilds `window`'s exact-shape stencil clip mask from scratch to match
	 * `currentState().clipMask` -- the shared step `clip()` and `restore()` both call, since either
	 * one can change which chain of ancestor clip layers (if any) is now current.
	 *
	 * Walks `currentState().clipMask`'s `parent` chain into root-to-leaf order and replays it
	 * through `RenderWindow::beginClipMaskBuild`/`addClipMaskLayer`/`endClipMaskBuild` -- a full
	 * rebuild rather than an incremental patch, so that two sibling `save()`/`clip()`/`restore()`
	 * blocks (e.g. two clipped panels drawn one after another) never see each other's leftover
	 * stencil writes: each rebuild starts from a cleared buffer, so nothing written for a since-
	 * `restore()`'d layer can leak into the next one. Cheap enough to call unconditionally on every
	 * `clip()`/`restore()` (not just when the chain actually changed) because it only runs on those
	 * relatively rare state-stack navigation calls, never per draw or per frame on its own -- see
	 * `RenderWindow::beginClipMaskBuild`'s documentation for why the buffer needs no explicit
	 * per-frame reset either.
	 */
	void rebuildClipMask();

	/**
	 * @brief One subpath of the current path -- an alias for `Path2D::Subpath`, so `fillSubpaths`/
	 * `strokeSubpaths`/`clipSubpaths` and the point-in-path/point-in-stroke helpers below can read
	 * either this `Canvas`'s own `currentPath` or an external `Path2D`'s `getSubpaths()` through the
	 * exact same parameter type.
	 */
	using Subpath = Path2D::Subpath;

	/**
	 * @brief Fills every subpath in `pathSubpaths` with the current fill color -- the shared body
	 * `fill()` and `fill(const Path2D&, FillRule)` both reduce to.
	 *
	 * @param pathSubpaths Subpaths to fill, in local space.
	 * @param rule Fill rule, as `fill()`'s.
	 */
	void fillSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule);

	/**
	 * @brief Strokes every subpath in `pathSubpaths` with the current stroke color and line width --
	 * the shared body `stroke()` and `stroke(const Path2D&)` both reduce to.
	 *
	 * @param pathSubpaths Subpaths to stroke, in local space.
	 */
	void strokeSubpaths(const std::vector<Subpath>& pathSubpaths);

	/**
	 * @brief Intersects the current clipping region with `pathSubpaths` -- the shared body `clip()`
	 * and `clip(const Path2D&, FillRule)` both reduce to.
	 *
	 * @param pathSubpaths Subpaths to clip to, in local space.
	 * @param rule Fill rule, as `clip()`'s.
	 */
	void clipSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule);

	/**
	 * @brief Tests whether a point falls inside `pathSubpaths` under `rule` -- the shared body
	 * `isPointInPath`'s two overloads both reduce to.
	 *
	 * @param pathSubpaths Subpaths to test against, in local space.
	 * @param rule Fill rule, as `isPointInPath`'s.
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @return `true` if the point falls inside `pathSubpaths` under `rule`.
	 */
	bool isPointInPathSubpaths(const std::vector<Subpath>& pathSubpaths, FillRule rule, float x,
			float y) const;

	/**
	 * @brief Tests whether a point falls within `pathSubpaths`' stroked outline at the current line
	 * width -- the shared body `isPointInStroke`'s two overloads both reduce to.
	 *
	 * @param pathSubpaths Subpaths to test against, in local space.
	 * @param x Test point's X coordinate.
	 * @param y Test point's Y coordinate.
	 * @return `true` if the point falls within half the current line width of any segment.
	 */
	bool isPointInStrokeSubpaths(const std::vector<Subpath>& pathSubpaths, float x, float y) const;

	/**
	 * @brief One layer of the exact-shape stencil clip mask: one `clip()` call's already-
	 * triangulated path geometry, plus the transform it was read through, linked to whatever clip
	 * layer (if any) was already active when that `clip()` call was made.
	 *
	 * Immutable once built (never mutated after `clip()` constructs it), and shared via
	 * `std::shared_ptr` rather than deep-copied, so `save()` copying a `State` -- and therefore its
	 * `clipMask` pointer -- is as cheap as copying `clipRect` already is: the same value-semantics
	 * trick that already lets `restore()` revert to a popped state's clip with no undo bookkeeping,
	 * generalized from one rectangle to a chain of exact shapes.
	 */
	struct ClipMaskLayer {
		/** @brief Local-to-world transform this layer's `triangles` draw through. */
		Mat4 transform = Mat4::identity();

		/** @brief View and render target active at the `clip()` call: a later rebuild uses these, not
		 * whatever is active by then. */
		View view;
		uint32_t framebuffer = 0;
		int targetWidth = 0;
		int targetHeight = 0;

		/** @brief This layer's path, already triangulated (ear-clipped, holes bridged) the same way
		 * `fill()`'s geometry is -- unfeathered, since a binary stencil test has no edge to feather. */
		std::vector<Vertex> triangles;

		/** @brief The clip layer active when this one's `clip()` call was made, or an empty pointer
		 * if none was. */
		std::shared_ptr<const ClipMaskLayer> parent;
	};

	RenderWindow& window;
	std::vector<State> stateStack;

	/* window.getClearCount() when the clip mask was last built. */
	uint64_t clipMaskClearCount = 0;

	/* Built by the first translucent dilated text. */
	std::shared_ptr<Shader> textDilationShader;

	/* save() calls refused for hitting the stack cap and not yet paid back by a restore(). */
	std::size_t overflowedSaveCount = 0;

	/* Every subpath started since the last beginPath(), in order; consumed by fill()/stroke(). See
	 * the class documentation's note on multiple subpaths. */
	Path2D currentPath;

	/* Triangle run under construction, reused across draws: fill(), stroke(), strokeRect() and
	 * submitQuad() each clear() it (never shrink it) on the way in and hand it to submitVertices on
	 * the way out, so a warm canvas builds its geometry without allocating per frame -- the same
	 * reason RenderWindow reserves its circleVertices member once instead of taking a local vector
	 * per call. One buffer is enough because none of those four paths runs inside another. */
	std::vector<Vertex> scratchVertices;

	/* fill()'s view of `subpaths`, reused for the same reason: one pointer per subpath, since the
	 * classification and triangulation it feeds only ever read the points. */
	std::vector<const std::vector<Vec2>*> scratchPathPoints;

	/* fillText()/strokeText()'s decoded string, reused for the same reason: decodeUtf8 reserves and
	 * pushes back one codepoint at a time, and both functions read the same string up to three times
	 * (measureText, the shadow pass, the main pass), so decoding into a member rather than a local
	 * turns three allocations per call, per frame, into none on a warm canvas. Neither runs inside
	 * the other, so one buffer is enough here too -- and measureText only ever reads what it is
	 * handed, never decodes. */
	std::u32string scratchCodepoints;
};

/**
 * @brief Triangulates a simple (non-self-intersecting) polygon with zero or more holes into a flat
 * triangle list, via ear clipping with hole-bridging -- the same routine `Canvas::fill` builds its
 * own geometry from, exposed here for a caller that wants a persistent `PrimitiveArray` (built once,
 * from a large static polygon) instead of a `Path2D` retriangulated on every `fill()` call.
 *
 * @param outer Outer contour points, treated as closed.
 * @param holes Each hole's points, treated as closed; every hole must already be known to lie
 * inside `outer` -- unlike `Canvas::fill`, this function does no nesting classification of its own.
 * @return Triangle corners, three `Vec2` per triangle, winding order unspecified; empty if `outer`
 * has fewer than 3 usable points.
 */
GL2D_API std::vector<Vec2> triangulatePolygonWithHoles(const std::vector<Vec2>& outer,
		const std::vector<const std::vector<Vec2>*>& holes);

} /* namespace gl2d */

#endif /* CANVAS_HPP_ */
