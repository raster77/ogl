#ifndef DRAWABLE_HPP_
#define DRAWABLE_HPP_

#include "gl2d/ApiExport.hpp"

namespace gl2d {

class RenderWindow;
struct RenderStates;

/**
 * @brief Interface for any object that can be submitted to `RenderWindow::draw`.
 *
 * User-defined drawables can implement this interface directly; built-in shapes
 * (`RectangleShape`, `Sprite`, `CircleShape`) already do.
 *
 * Header-only, yet marked `GL2D_API`: it is the base of every exported shape, and a shared build
 * otherwise gives it one hidden typeinfo/vtable per module (`dynamic_cast`/`typeid` across the
 * library boundary then fail) and MSVC warning C4275 on each exported class deriving from it.
 */
class GL2D_API Drawable {
public:
	virtual ~Drawable() = default;

protected:
	friend class RenderWindow;

	/**
	 * @brief Submits this object's geometry to the given render target.
	 *
	 * Called by `RenderWindow::draw`; implementations should call `target`'s low-level submission
	 * methods (`drawQuad`, `drawCircle`, ...) rather than drawing directly.
	 *
	 * @param target Render window this object is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	virtual void draw(RenderWindow& target, const RenderStates& states) const = 0;
};

} /* namespace gl2d */

#endif /* DRAWABLE_HPP_ */
