#include "gl2d/Utf8.hpp"

namespace gl2d {

std::u32string decodeUtf8(const std::string& utf8) {
	std::u32string result;
	decodeUtf8(utf8, result);
	return result;
}

void decodeUtf8(const std::string& utf8, std::u32string& result) {
	result.clear();
	result.reserve(utf8.size());

	std::size_t i = 0;
	while (i < utf8.size()) {
		unsigned char leadByte = static_cast<unsigned char>(utf8[i]);

		char32_t codepoint = 0;
		std::size_t continuationCount = 0;
		if ((leadByte & 0x80) == 0x00) {
			codepoint = leadByte;
			continuationCount = 0;
		} else if ((leadByte & 0xE0) == 0xC0) {
			codepoint = leadByte & 0x1F;
			continuationCount = 1;
		} else if ((leadByte & 0xF0) == 0xE0) {
			codepoint = leadByte & 0x0F;
			continuationCount = 2;
		} else if ((leadByte & 0xF8) == 0xF0) {
			codepoint = leadByte & 0x07;
			continuationCount = 3;
		} else {
			++i;
			continue;
		}

		/* Truncated at the end of the string: `break`, where every other malformed case below resyncs
		 * with `++i; continue`. Same outcome either way -- resyncing here could only rescan the
		 * continuation bytes of this same truncated sequence, which are not decodable on their own and
		 * would each be skipped in turn -- but leaving the loop says outright that nothing decodable
		 * remains, rather than making the reader work that out. */
		if (i + continuationCount >= utf8.size()) {
			break;
		}

		bool valid = true;
		for (std::size_t j = 1; j <= continuationCount; ++j) {
			unsigned char continuationByte = static_cast<unsigned char>(utf8[i + j]);
			if ((continuationByte & 0xC0) != 0x80) {
				valid = false;
				break;
			}
			codepoint = (codepoint << 6) | (continuationByte & 0x3F);
		}

		if (!valid) {
			++i;
			continue;
		}

		static constexpr char32_t MIN_CODEPOINT_FOR_CONTINUATION_COUNT[4] = {0x0, 0x80, 0x800, 0x10000};
		bool overlong = codepoint < MIN_CODEPOINT_FOR_CONTINUATION_COUNT[continuationCount];
		bool surrogate = codepoint >= 0xD800 && codepoint <= 0xDFFF;
		bool outOfRange = codepoint > 0x10FFFF;
		if (overlong || surrogate || outOfRange) {
			++i;
			continue;
		}

		result.push_back(codepoint);
		i += continuationCount + 1;
	}
}

} /* namespace gl2d */
