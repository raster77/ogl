#ifndef TEXT_HPP_
#define TEXT_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Color.hpp"
#include "gl2d/Drawable.hpp"
#include "gl2d/Rect.hpp"
#include "gl2d/Font.hpp"
#include "gl2d/Transformable.hpp"

#include <memory>
#include <string>

namespace gl2d {

/**
 * @brief A string of text rendered with a `Font`.
 *
 * Its local bounding box has `(0, 0)` at the top-left corner of the first line (see
 * `getLocalBounds`); combine with `Transformable::setOrigin` to rotate or scale around a different
 * pivot, e.g. its center.
 *
 * Only codepoints in the font's baked range render (`Font::FIRST_CODEPOINT`/`CODEPOINT_COUNT`,
 * printable ASCII plus Latin-1 Supplement, plus `Font::EXTRA_CODEPOINTS`' handful of UI symbols);
 * `'\n'` starts a new line, and any other unsupported codepoint is silently skipped.
 */
class GL2D_API Text : public Drawable, public Transformable {
public:
	/**
	 * @brief Builds an empty text with no font set.
	 */
	Text();

	/**
	 * @brief Builds a text from a UTF-8 encoded string.
	 *
	 * A convenience over the `std::u32string` overload: `string` is decoded as UTF-8 into Unicode
	 * codepoints first. A `Font` only bakes a fixed codepoint range, so any decoded codepoint outside
	 * it still renders nothing (see the class-level note), but it is decoded correctly rather than
	 * silently mangled.
	 *
	 * @param font Font to render with.
	 * @param string UTF-8 encoded string to display.
	 * @param characterSize Character size, in pixels.
	 */
	Text(const std::shared_ptr<Font>& font, const std::string& string, float characterSize = 30.0f);

	/**
	 * @brief Builds a text from a Unicode string.
	 *
	 * @param font Font to render with.
	 * @param string String to display, as the codepoints `Event::TextEntered` reports.
	 * @param characterSize Character size, in pixels.
	 */
	Text(const std::shared_ptr<Font>& font, const std::u32string& string, float characterSize = 30.0f);

	/**
	 * @brief Sets the font this text renders with.
	 *
	 * @param newFont New font; an empty pointer clears it, drawing nothing.
	 */
	void setFont(const std::shared_ptr<Font>& newFont);

	/**
	 * @brief Gets the font this text renders with.
	 *
	 * @return The current font, or an empty pointer if none is set.
	 */
	const std::shared_ptr<Font>& getFont() const;

	/**
	 * @brief Sets the displayed string from UTF-8 encoded text; see the UTF-8 constructor.
	 *
	 * @param newString New UTF-8 encoded string; `'\n'` starts a new line.
	 */
	void setString(const std::string& newString);

	/**
	 * @brief Sets the displayed string.
	 *
	 * @param newString New string; `'\n'` starts a new line.
	 */
	void setString(const std::u32string& newString);

	/**
	 * @brief Gets the displayed string.
	 *
	 * @return The current string, as Unicode codepoints.
	 */
	const std::u32string& getString() const;

	/**
	 * @brief Sets the character size.
	 *
	 * @param newCharacterSize New character size, in pixels.
	 */
	void setCharacterSize(float newCharacterSize);

	/**
	 * @brief Gets the character size.
	 *
	 * @return The current character size, in pixels.
	 */
	float getCharacterSize() const;

	/**
	 * @brief Sets the fill color.
	 *
	 * @param newColor New fill color.
	 */
	void setColor(const Color& newColor);

	/**
	 * @brief Gets the fill color.
	 *
	 * @return The current fill color.
	 */
	const Color& getColor() const;

	/**
	 * @brief Gets the local bounding box of the whole string.
	 *
	 * Meant for centering or layout via `Transformable::setOrigin`, the same way `RectangleShape`'s
	 * and `Sprite`'s size does. Its
	 * `left`/`top` are always `(0, 0)`, the top-left corner of the first line; `getSize()` is the part
	 * layout code usually wants.
	 *
	 * This is an *advance* box, not an ink box: it spans the pen's travel, not the glyphs' own pixels,
	 * so a glyph with a negative left bearing, or one overhanging its own advance, can draw slightly
	 * outside it horizontally.
	 *
	 * @return Width (of the widest line) and height (one font line height per line), in pixels,
	 * at `(0, 0)`; zero-sized for an empty string or a text with no valid font set.
	 */
	FloatRect getLocalBounds() const;

	/**
	 * @brief Gets the text's bounding box in world space, for hit-testing/collision (a clickable
	 * label, say).
	 *
	 * `Transformable::getGlobalTransform()` applied to `getLocalBounds()`, so it follows a parent set
	 * with `Transformable::setParent` just like the shapes' bounds do. Inherits the local box's
	 * advance-box semantics (see `getLocalBounds`).
	 *
	 * @return The text's world-space bounding box.
	 */
	FloatRect getGlobalBounds() const;

protected:
	/**
	 * @brief Submits this text's glyph quads to the render window.
	 *
	 * @param target Render window this shape is being drawn into.
	 * @param states Extra per-draw state (e.g. a custom shader) to draw with.
	 */
	void draw(RenderWindow& target, const RenderStates& states) const override;

private:
	std::shared_ptr<Font> font;
	std::u32string string;
	float characterSize;
	Color color;
};

} /* namespace gl2d */

#endif /* TEXT_HPP_ */
