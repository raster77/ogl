#include "StbVorbisDecodingBackend.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/*
	 * No AudioEngine needed: this drives the decoding backend directly. Never skips.
	 *
	 * Opened through onInitMemory, purely because it is the shortest way to get a data source here
	 * (the bytes must outlive it, hence a vector living to the end of main). What is under test is
	 * the shared ma_data_source vtable every opener hands back, and stbVorbisRead in particular;
	 * VorbisDecoderBufferLifetime.cpp is the test that exercises the production opener.
	 */
	std::ifstream file("assets/test-tone.ogg", std::ios::binary);
	const std::vector<unsigned char> fileBytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	ma_data_source* source = nullptr;
	ma_result result = fileBytes.empty() ? MA_DOES_NOT_EXIST
			: gl2d::stbVorbisDecodingBackendVTable.onInitMemory(nullptr, fileBytes.data(), fileBytes.size(), nullptr,
					nullptr, &source);
	if (result != MA_SUCCESS) {
		std::printf("SKIP: assets/test-tone.ogg could not be opened (run from the repository root)\n");
		return 77;
	}

	ma_uint32 channels = 0;
	ma_data_source_get_data_format(source, nullptr, &channels, nullptr, nullptr, 0);
	ma_uint64 length = 0;
	ma_data_source_get_length_in_pcm_frames(source, &length);
	check("the ogg reports a non-zero length", length > 0);

	/* Drain it, then read once more: the read past the end must say so rather than report a
	 * successful read of nothing. */
	std::vector<short> block(1024 * channels);
	ma_uint64 totalRead = 0;
	for (;;) {
		ma_uint64 framesRead = 0;
		result = ma_data_source_read_pcm_frames(source, block.data(), 1024, &framesRead);
		totalRead += framesRead;
		if (result != MA_SUCCESS) {
			break;
		}
	}
	check("draining the stream ends on MA_AT_END", result == MA_AT_END);
	check("the whole stream was read", totalRead >= length);

	ma_uint64 framesRead = 0;
	check("a read past the end reports MA_AT_END",
			ma_data_source_read_pcm_frames(source, block.data(), 1024, &framesRead) == MA_AT_END);
	check("a read past the end reads no frames", framesRead == 0);

	/*
	 * The reason the two checks above matter, and the one this test exists for. A forward seek
	 * takes miniaudio's read-and-discard path (ma_data_source_read_pcm_frames_from_backend with a
	 * null output buffer), which loops until it has consumed the requested frame count and breaks
	 * only on a result other than MA_SUCCESS. A decoder that answers "success, zero frames" at the
	 * end of its stream therefore never lets that loop terminate -- on the audio thread, in a
	 * release build, with no diagnostic. Run on its own thread with a deadline so a regression
	 * reports a failure instead of hanging the test run forever.
	 */
	ma_data_source_seek_to_pcm_frame(source, 0);
	std::atomic<bool> returned(false);
	ma_result seekResult = MA_SUCCESS;
	ma_uint64 framesSeeked = 0;
	std::thread seeker([&]() {
		seekResult = ma_data_source_seek_pcm_frames(source, length + 100000, &framesSeeked);
		returned.store(true);
	});

	for (int i = 0; i < 500 && !returned.load(); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}

	if (!returned.load()) {
		check("seeking past the end returns instead of spinning forever", false);
		std::printf("FAIL (the seek never returned -- exiting without joining the stuck thread)\n");
		std::fflush(stdout);
		std::_Exit(1);
	}
	seeker.join();

	check("seeking past the end returns instead of spinning forever", true);
	check("seeking past the end reports MA_AT_END", seekResult == MA_AT_END);

	gl2d::stbVorbisDecodingBackendVTable.onUninit(nullptr, source, nullptr);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
