#ifndef WORLDGRID_HPP_
#define WORLDGRID_HPP_

#include "gl2d/PrimitiveArray.hpp"

namespace gl2d {
class RenderWindow;
class View;
} /* namespace gl2d */

namespace boids {

/**
 * @brief A world-space reference grid, drawn only over the square world it describes and only
 * across the part of it the camera can currently see.
 *
 * The lines are laid out on world coordinates, never on screen ones, so they stay welded to the
 * same positions under any pan or zoom -- which is the whole point of drawing them: they turn a
 * camera move into something the eye can measure, and make the torus boundary visible, since the
 * grid stops exactly where the world wraps.
 *
 * The spacing is chosen per frame from how much world is on screen, following the 1-2-5 sequence
 * an axis ruler uses, so the grid neither collapses into a solid block when zoomed out nor
 * vanishes entirely when zoomed in. Because a step is picked to keep roughly a fixed *number* of
 * divisions on screen, the line count -- and so the cost -- barely changes with zoom, even though
 * the world is thousands of units across.
 */
class WorldGrid {
public:
	/**
	 * @brief Builds a grid describing a square world.
	 *
	 * @param worldSize Edge length of the world, in world units; the grid spans `[0, worldSize]`
	 * on both axes and nothing outside it.
	 */
	explicit WorldGrid(float worldSize);

	/**
	 * @brief Draws the grid.
	 *
	 * @param window Window to draw into; `view` must already be the active view on it, since the
	 * lines are submitted in world coordinates.
	 * @param view Camera the scene is being drawn with, used to pick the spacing and to skip every
	 * line that falls outside it.
	 */
	void draw(gl2d::RenderWindow& window, const gl2d::View& view);

private:
	/**
	 * @brief Chooses the spacing between minor lines for a given amount of visible world.
	 *
	 * @param visibleWidth Width of world currently on screen, in world units.
	 * @return A spacing from the 1-2-5 sequence, in world units.
	 */
	float chooseSpacing(float visibleWidth) const;

	float worldSize;

	/* Rebuilt every frame -- the visible range and the spacing both change with the camera -- but
	 * held as a member so its storage is reused rather than reallocated per frame. */
	gl2d::PrimitiveArray lines{gl2d::PrimitiveType::Lines};
};

} /* namespace boids */

#endif /* WORLDGRID_HPP_ */
