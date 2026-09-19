#include "StbVorbisDecodingBackend.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/*
	 * No AudioEngine needed. Never skips (short of a missing fixture).
	 *
	 * The bridge's cursor used to be stb_vorbis_get_sample_offset, which is where the *decoder*
	 * stands ("next frame to decode") -- up to half a vorbis frame ahead of what had been read.
	 * ma_decoder skips a seek whose target equals the reported cursor, so a seek landing on a frame
	 * boundary silently did nothing. The cursor has to be the count of frames handed out.
	 */
	std::ifstream file("assets/test-tone.ogg", std::ios::binary);
	const std::vector<unsigned char> fileBytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	ma_data_source* source = nullptr;
	if (fileBytes.empty() || gl2d::stbVorbisDecodingBackendVTable.onInitMemory(nullptr, fileBytes.data(),
			fileBytes.size(), nullptr, nullptr, &source) != MA_SUCCESS) {
		std::printf("SKIP: assets/test-tone.ogg could not be opened (run from the repository root)\n");
		return 77;
	}

	ma_uint64 cursor = 12345;
	ma_data_source_get_cursor_in_pcm_frames(source, &cursor);
	check("a fresh source's cursor is 0", cursor == 0);

	std::vector<short> block(1000);
	ma_uint64 framesRead = 0;
	ma_data_source_read_pcm_frames(source, block.data(), 100, &framesRead);
	ma_data_source_get_cursor_in_pcm_frames(source, &cursor);
	check("reading 100 frames puts the cursor at exactly 100", framesRead == 100 && cursor == 100);

	ma_data_source_read_pcm_frames(source, block.data(), 1, &framesRead);
	ma_data_source_get_cursor_in_pcm_frames(source, &cursor);
	check("one more frame: exactly 101", cursor == 101);

	/* A seek back to where the decoder (not the reader) stands must still take effect: compare
	 * what it reads with a fresh decode of the same frames. */
	std::vector<short> fromSeek(500);
	std::vector<short> fromStart(1000);
	check("seek to frame 0 succeeds", ma_data_source_seek_to_pcm_frame(source, 0) == MA_SUCCESS);
	ma_data_source_get_cursor_in_pcm_frames(source, &cursor);
	check("seek puts the cursor at its target", cursor == 0);
	ma_data_source_read_pcm_frames(source, fromStart.data(), 1000, &framesRead);
	check("seek to frame 500 succeeds", ma_data_source_seek_to_pcm_frame(source, 500) == MA_SUCCESS);
	ma_data_source_read_pcm_frames(source, fromSeek.data(), 500, &framesRead);
	bool same = framesRead == 500;
	for (int i = 0; same && i < 500; ++i) {
		/* stb_vorbis's seek is sample-exact, but allow a rounding step in the overlap-add. */
		same = fromSeek[i] - fromStart[500 + i] <= 1 && fromStart[500 + i] - fromSeek[i] <= 1;
	}
	check("frames read after a seek match a straight decode", same);
	ma_data_source_get_cursor_in_pcm_frames(source, &cursor);
	check("cursor after seek + read is target + frames read", cursor == 1000);

	check("a seek beyond 32 bits is refused, not truncated",
			ma_data_source_seek_to_pcm_frame(source, 0x100000000ULL + 500) != MA_SUCCESS);

	ma_uint64 length = 0;
	check("length is known", ma_data_source_get_length_in_pcm_frames(source, &length) == MA_SUCCESS && length > 0);

	gl2d::stbVorbisDecodingBackendVTable.onUninit(nullptr, source, nullptr);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
