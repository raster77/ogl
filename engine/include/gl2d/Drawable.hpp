#ifndef DRAWABLE_HPP_
#define DRAWABLE_HPP_

namespace gl2d {

class RenderWindow;
struct RenderStates;

/**
 * @brief Interface for any object that can be submitted to `RenderWindow::draw`, in the style of
 * SFML's `sf::Drawable`.
 *
 * User-defined drawables can implement this interface directly; built-in shapes
 * (`RectangleShape`, `Sprite`, `CircleShape`) already do.
 */
class Drawable {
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
