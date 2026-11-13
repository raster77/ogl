#ifndef FONTFILE_HPP_
#define FONTFILE_HPP_

#include "gl2d/ApiExport.hpp"

#include <string>
#include <vector>

namespace gl2d {

/**
 * @brief Reads a whole font file into memory, for `stb_truetype` to parse.
 *
 * Internal-only helper shared by `Font` and `SdfFont`'s loading constructors -- deliberately left out
 * of `Gl2d.hpp`, like `Utf8.hpp`. Logs the reason to `std::cerr` on failure, so a caller only has to
 * return.
 *
 * @param path Path to the font file, UTF-8 encoded (also on Windows).
 * @param data Receives the file's bytes; left unspecified on failure.
 * @return `true` if the file was opened, is non-empty and was read completely.
 */
GL2D_API bool readFontFile(const std::string& path, std::vector<unsigned char>& data);

} /* namespace gl2d */

#endif /* FONTFILE_HPP_ */
