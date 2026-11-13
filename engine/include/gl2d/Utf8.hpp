#ifndef UTF8_HPP_
#define UTF8_HPP_

#include "gl2d/ApiExport.hpp"

#include <string>

namespace gl2d {

/**
 * @brief Decodes a UTF-8 byte string into Unicode codepoints.
 *
 * Internal-only helper shared by `Text` and `SdfText`'s UTF-8 string constructors/setters --
 * deliberately left out of `Gl2d.hpp`, like `Buffer.hpp`/`VertexArray.hpp`.
 *
 * A malformed sequence (a stray continuation byte, an invalid leading byte, one truncated at the end
 * of the string, an overlong encoding, an encoded surrogate half, or a codepoint past U+10FFFF) is
 * skipped one byte at a time rather than propagated as an aberrant codepoint -- `char` is signed on
 * both MSVC and GCC/x86, so treating bytes as plain `char32_t` would turn any byte above 0x7F into a
 * huge negative-cast value that a font's glyph lookup would always reject, silently dropping every
 * non-ASCII character.
 *
 * @param utf8 UTF-8 encoded string.
 * @return The decoded codepoints, in order.
 */
GL2D_API std::u32string decodeUtf8(const std::string& utf8);

/**
 * @brief Decodes a UTF-8 byte string into an existing codepoint buffer, reusing its capacity.
 *
 * Same decoding as the returning overload above, which is written in terms of this one -- the only
 * difference is that `result` is cleared rather than allocated, so a caller holding a scratch
 * buffer across frames (`Canvas::scratchCodepoints`, feeding `fillText`/`strokeText`) decodes on
 * the render path without a heap allocation per call.
 *
 * @param utf8 UTF-8 encoded string.
 * @param result Buffer to decode into; cleared first, never shrunk.
 */
GL2D_API void decodeUtf8(const std::string& utf8, std::u32string& result);

} /* namespace gl2d */

#endif /* UTF8_HPP_ */
