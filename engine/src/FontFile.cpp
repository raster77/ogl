#include "gl2d/FontFile.hpp"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace gl2d {

bool readFontFile(const std::string& path, std::vector<unsigned char>& data) {
	/*
	 * Paths are UTF-8. std::ifstream(std::string) ends in fopen, which on Windows reads the bytes in
	 * the ANSI code page, so an accented or CJK character anywhere in the path failed to open. Built
	 * from a std::u8string, the path is converted to the platform's native encoding, and libstdc++
	 * opens it by its wide name (_wfopen) on Windows. The conversion throws on invalid UTF-8, which
	 * is then just one more unopenable path.
	 */
	std::filesystem::path nativePath;
	try {
		nativePath = std::filesystem::path(std::u8string(path.begin(), path.end()));
	} catch (const std::exception&) {
		std::cerr << "[gl2d] failed to open font (invalid UTF-8 path): " << path << std::endl;
		return false;
	}

	std::ifstream file(nativePath, std::ios::binary | std::ios::ate);
	if (!file) {
		std::cerr << "[gl2d] failed to open font: " << path << std::endl;
		return false;
	}

	std::streamsize fileSize = file.tellg();
	file.seekg(0, std::ios::beg);

	if (fileSize <= 0) {
		std::cerr << "[gl2d] empty or unreadable font: " << path << std::endl;
		return false;
	}

	data.resize(static_cast<size_t>(fileSize));
	if (!file.read(reinterpret_cast<char*>(data.data()), fileSize)) {
		std::cerr << "[gl2d] failed to read font: " << path << std::endl;
		return false;
	}

	return true;
}

} /* namespace gl2d */
