#ifndef CANVASPATTERN_HPP_
#define CANVASPATTERN_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Math.hpp"
#include "gl2d/Texture.hpp"

#include <memory>

namespace gl2d {

/**
 * @brief How a `CanvasPattern` tiles its image beyond its own bounds, in the style of the real
 * Canvas 2D API's `createPattern` repetition argument.
 *
 * A clamped axis (every value but `Repeat`) is approximated by `GL_CLAMP_TO_EDGE`, i.e. the
 * texture's own edge row/column of texels stretches outward forever along that axis -- not the
 * real API's actual behavior, which stops painting anything at all past the image's edge on a
 * clamped axis (transparent beyond it). This engine's `Texture2D` has no "clamp to a transparent
 * border" wrap mode, only edge-clamp, so `RepeatX`/`RepeatY`/`NoRepeat` read as a streak of the
 * edge pixels' color rather than empty space beyond the tile -- correct where a pattern's edge
 * pixels already are the color the surrounding fill should read as (a common case: a swatch cut
 * from a larger flat-ish texture), visibly different otherwise (a pattern with a hard, contrasting
 * edge).
 */
enum class PatternRepetition {
	/** @brief Tiles along both axes -- the real API's `"repeat"`, and its default. */
	Repeat,
	/** @brief Tiles along the horizontal axis, clamps (stretches the edge column of texels on)
	 * the vertical one -- approximates the real API's `"repeat-x"`; see this enum's own
	 * documentation for how the clamped axis differs from the real API's. */
	RepeatX,
	/** @brief Tiles along the vertical axis, clamps (stretches the edge row of texels on) the
	 * horizontal one -- approximates the real API's `"repeat-y"`; see this enum's own
	 * documentation for how the clamped axis differs from the real API's. */
	RepeatY,
	/** @brief Clamps (stretches the edge texels on) both axes -- approximates the real API's
	 * `"no-repeat"`; see this enum's own documentation for how this differs from the real API's. */
	NoRepeat
};

/**
 * @brief An image usable as `Canvas`'s fill/stroke style, in the style of the real Canvas 2D API's
 * `CanvasPattern` -- built by `Canvas::createPattern`.
 *
 * Unlike `CanvasGradient`, which this engine can only sample per mesh-vertex and let the GPU
 * interpolate (see that class's documentation), a pattern is sampled by the GPU once per pixel,
 * the same texture-mapping every `drawImage`/`Sprite` already does -- so a pattern fill shows no
 * mesh faceting at any tile size, unlike a gradient. `Canvas::fill`/`Canvas::stroke` reach this by
 * building their usual flat-colored geometry (white, scaled by `globalAlpha`) and deriving each
 * vertex's texture coordinate from its own local position via `texCoordAt`, before handing the
 * whole run to `RenderWindow::drawPrimitives` along with this pattern's texture; `Canvas::fillRect`/
 * `Canvas::strokeRect`'s axis-aligned quads go through `RenderWindow::drawQuad` directly instead,
 * the same batched path an untextured flat fill takes.
 *
 * A pattern's image tiles starting at local-space `(0, 0)` -- the coordinate system active when it
 * is later drawn *with*, not the one active when it was created, matching `CanvasGradient`'s same
 * convention -- one tile covering `[0, texture width)` by `[0, texture height)` local units, and
 * repeating from there per `repetition`. The real API also accepts a `DOMMatrix` to transform a
 * pattern independently of the shape it fills (`CanvasPattern::setTransform`); this smaller surface
 * has no equivalent -- a pattern always tiles at its image's native size and orientation.
 */
class GL2D_API CanvasPattern {
public:
	/**
	 * @brief Builds a pattern from a texture and a repetition mode.
	 *
	 * Sets `texture`'s wrap mode from `repetition` (`Texture2D::setRepeat`), so a texture shared
	 * with another draw call (a `Sprite`, another pattern) has its wrap mode changed too --
	 * `CanvasPattern` does not clone the texture, the same sharing `Canvas::drawImage` already
	 * relies on for its own `std::shared_ptr<Texture2D>` argument.
	 *
	 * @param texture Image to tile; an empty or invalid pointer makes a fill/stroke drawn with this
	 * pattern a no-op, matching `drawImage`'s own handling of one.
	 * @param repetition How the image tiles beyond its own bounds.
	 */
	CanvasPattern(const std::shared_ptr<Texture2D>& texture, PatternRepetition repetition);

	/**
	 * @brief Gets this pattern's texture.
	 *
	 * @return The texture given to the constructor.
	 */
	const std::shared_ptr<Texture2D>& getTexture() const;

	/**
	 * @brief Gets this pattern's repetition mode.
	 *
	 * @return The mode given to the constructor.
	 */
	PatternRepetition getRepetition() const;

	/**
	 * @brief Converts a point in the coordinate system this pattern is drawn in to the texture
	 * coordinate that samples it -- one tile per `texture` dimension, wrapped per `repetition`
	 * (via the texture's own `GL_REPEAT`/`GL_CLAMP_TO_EDGE` wrap mode, set at construction).
	 *
	 * @param point Point to convert, local space.
	 * @return The matching texture coordinate; `(0, 0)` if `texture` is empty, invalid, or has a
	 * zero dimension.
	 */
	Vec2 texCoordAt(const Vec2& point) const;

private:
	std::shared_ptr<Texture2D> texture;
	PatternRepetition repetition;
};

} /* namespace gl2d */

#endif /* CANVASPATTERN_HPP_ */
