#include "gl2d/StbVorbisDecodingBackend.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* A read cursor over a file's bytes that remembers how much of it was actually consumed -- which
 * is the whole measurement here. */
static std::vector<unsigned char> fileBytes;
static std::size_t cursor = 0;
static std::size_t highWaterMark = 0;

static ma_result onRead(void* /*userData*/, void* out, std::size_t bytesToRead, std::size_t* bytesRead) {
	std::size_t available = fileBytes.size() - cursor;
	std::size_t taken = bytesToRead < available ? bytesToRead : available;
	std::memcpy(out, fileBytes.data() + cursor, taken);
	cursor += taken;
	if (cursor > highWaterMark) {
		highWaterMark = cursor;
	}
	*bytesRead = taken;
	return taken == 0 ? MA_AT_END : MA_SUCCESS;
}

static ma_result onSeek(void* /*userData*/, ma_int64 offset, ma_seek_origin origin) {
	ma_int64 base = (origin == ma_seek_origin_current) ? static_cast<ma_int64>(cursor) : 0;
	ma_int64 target = base + offset;
	if (target < 0 || static_cast<std::size_t>(target) > fileBytes.size()) {
		return MA_BAD_SEEK;
	}
	cursor = static_cast<std::size_t>(target);
	return MA_SUCCESS;
}

static ma_result onTell(void* /*userData*/, ma_int64* offsetOut) {
	*offsetOut = static_cast<ma_int64>(cursor);
	return MA_SUCCESS;
}

static bool load(const char* path) {
	fileBytes.clear();
	cursor = 0;
	highWaterMark = 0;
	std::FILE* file = std::fopen(path, "rb");
	if (file == nullptr) {
		return false;
	}
	std::fseek(file, 0, SEEK_END);
	fileBytes.resize(static_cast<std::size_t>(std::ftell(file)));
	std::fseek(file, 0, SEEK_SET);
	bool ok = std::fread(fileBytes.data(), 1, fileBytes.size(), file) == fileBytes.size();
	std::fclose(file);
	return ok;
}

int main() {
	/*
	 * No AudioEngine needed: this drives the decoding backend directly. Never skips.
	 *
	 * miniaudio offers a custom decoding backend every file it is asked to open, *before* its own
	 * built-in ones. Since this backend's only way into stb_vorbis is to hand it a complete buffer,
	 * a naive onInit reads the entire file into memory before stb_vorbis can say "not mine" -- so
	 * every .wav, .mp3 and .flac the project loads paid a full extra read and, briefly, twice its
	 * compressed size in RAM, to reach a decoder that was never going to accept it. Measured on a
	 * 16MB flac: 36MB of peak RSS, against 19MB once the container magic is checked first.
	 *
	 * What this pins is that giving up is cheap, which no decode-level assertion can show: the
	 * .wav still decodes either way (SoundBufferWavDecoding.cpp), through miniaudio's own backend,
	 * and only the bytes consumed on the way there tell the two implementations apart.
	 */
	if (!load("assets/test-tone.wav")) {
		std::printf("SKIP: assets/test-tone.wav not readable (run from the repository root)\n");
		return 77;
	}
	check("the wav fixture is far larger than one read chunk", fileBytes.size() > 64 * 1024);

	ma_data_source* backend = nullptr;
	ma_result result = gl2d::stbVorbisDecodingBackendVTable.onInit(nullptr, onRead, onSeek, onTell,
			nullptr, nullptr, nullptr, &backend);
	check("a .wav is refused by the vorbis backend", result != MA_SUCCESS);
	check("no data source is handed back on refusal", backend == nullptr);

	std::printf("      read %zu of %zu bytes before giving up\n", highWaterMark, fileBytes.size());
	check("it gives up without reading the whole file", highWaterMark < fileBytes.size());
	check("it gives up within one 4096-byte chunk", highWaterMark <= 4096);

	/* The other half: the shortcut must not cost a real .ogg anything. A truncated one still has to
	 * reach stb_vorbis and be rejected there, on its content rather than on its first four bytes. */
	if (!load("assets/test-tone.ogg")) {
		std::printf("SKIP: assets/test-tone.ogg not readable\n");
		return 77;
	}
	backend = nullptr;
	result = gl2d::stbVorbisDecodingBackendVTable.onInit(nullptr, onRead, onSeek, onTell,
			nullptr, nullptr, nullptr, &backend);
	check("a real .ogg is still accepted", result == MA_SUCCESS);
	check("and it was read in full", highWaterMark == fileBytes.size());
	if (result == MA_SUCCESS) {
		gl2d::stbVorbisDecodingBackendVTable.onUninit(nullptr, backend, nullptr);
	}

	if (!load("assets/corrupt-tone.ogg")) {
		std::printf("SKIP: assets/corrupt-tone.ogg not readable\n");
		return 77;
	}
	backend = nullptr;
	result = gl2d::stbVorbisDecodingBackendVTable.onInit(nullptr, onRead, onSeek, onTell,
			nullptr, nullptr, nullptr, &backend);
	check("a truncated .ogg is still refused, on its content", result != MA_SUCCESS);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
