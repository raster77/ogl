#ifndef UTF8PATH_HPP_
#define UTF8PATH_HPP_

#ifdef _WIN32

#include <exception>
#include <filesystem>
#include <string>

namespace gl2d {

/**
 * @brief Converts a UTF-8 path to the wide string Windows' file APIs expect.
 *
 * Every path this module takes is UTF-8. On Windows, handing one to miniaudio's narrow `*_file`
 * functions ends in `fopen`, which reads the bytes in the ANSI code page instead: `C:\Users\Élodie`
 * or `Musique\Été` then simply fails to open. The wide `*_w` variants go through `_wfopen`, which is
 * what this conversion feeds.
 *
 * @param path The path, UTF-8 encoded.
 * @return The same path as UTF-16, or an empty string if `path` is not valid UTF-8 -- which the
 * caller then fails to open, the same outcome as any other unusable path.
 */
inline std::wstring widenUtf8Path(const std::string& path) {
	try {
		return std::filesystem::path(std::u8string(path.begin(), path.end())).wstring();
	} catch (const std::exception&) {
		return std::wstring();
	}
}

} /* namespace gl2d */

#endif /* _WIN32 */

#endif /* UTF8PATH_HPP_ */
