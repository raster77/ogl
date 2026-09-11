#include "gl2d/StbVorbisDecodingBackend.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/*
 * The bytes of assets/test-tone.ogg, plus a read/seek cursor over them, so the decoder can be
 * opened through the backend's *generic* onInit -- the entry point both Music (streaming) and
 * SoundBuffer (ma_decode_file, via ma_decoder_init_vfs) actually land on. onInitFile is never
 * reached by either, so opening through it here would test nothing that ships.
 */
static std::vector<unsigned char> fileBytes;
static std::size_t cursor = 0;

static ma_result onRead(void* /*userData*/, void* out, std::size_t bytesToRead, std::size_t* bytesRead) {
	std::size_t available = fileBytes.size() - cursor;
	std::size_t taken = bytesToRead < available ? bytesToRead : available;
	std::memcpy(out, fileBytes.data() + cursor, taken);
	cursor += taken;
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

/** Decodes a whole data source to interleaved s16, one 1024-frame block at a time. */
static std::vector<short> decodeAll(ma_data_source* source, ma_uint32 channels) {
	std::vector<short> pcm;
	std::vector<short> block(1024 * channels);
	for (;;) {
		ma_uint64 framesRead = 0;
		ma_result result = ma_data_source_read_pcm_frames(source, block.data(), 1024, &framesRead);
		pcm.insert(pcm.end(), block.begin(), block.begin() + static_cast<std::ptrdiff_t>(framesRead * channels));
		if (result != MA_SUCCESS || framesRead == 0) {
			return pcm;
		}
	}
}

/*
 * Scribbles over whatever the allocator hands back, so a block freed just before this runs is
 * likely to come back full of 0xCD rather than still holding its old contents. This is what turns
 * a read of freed memory from silently-correct into observably-wrong: the bug this test covers
 * left stb_vorbis pointing at a std::vector's storage that onInit had already destroyed, and a
 * freed block usually still reads back intact, which is exactly why it survived a full ogg test
 * suite unnoticed. Not reusing the block is possible, in which case this test passes without
 * proving anything -- it can be weak, but it can never fail on correct code.
 */
static void churnHeap() {
	const std::size_t sizes[] = { 4096, 8192, 16384, 8192, 32768, 8192 };
	void* blocks[64];
	for (int i = 0; i < 64; ++i) {
		blocks[i] = std::malloc(sizes[i % 6]);
		if (blocks[i] != nullptr) {
			std::memset(blocks[i], 0xCD, sizes[i % 6]);
		}
	}
	for (int i = 0; i < 64; ++i) {
		std::free(blocks[i]);
	}
}

int main() {
	/* No AudioEngine needed: this drives the decoding backend directly. Never skips. */
	std::FILE* file = std::fopen("assets/test-tone.ogg", "rb");
	if (file == nullptr) {
		std::printf("SKIP: assets/test-tone.ogg not found (run from the repository root)\n");
		return 77;
	}
	std::fseek(file, 0, SEEK_END);
	fileBytes.resize(static_cast<std::size_t>(std::ftell(file)));
	std::fseek(file, 0, SEEK_SET);
	std::size_t got = std::fread(fileBytes.data(), 1, fileBytes.size(), file);
	std::fclose(file);
	if (got != fileBytes.size()) {
		std::printf("SKIP: could not read assets/test-tone.ogg\n");
		return 77;
	}

	/*
	 * Reference decode, through onInitMemory over a buffer this test owns and keeps alive: the one
	 * opener whose input lifetime is the caller's problem by contract, so it cannot be affected by
	 * the bug under test and can be trusted as the expected output.
	 */
	ma_data_source* reference = nullptr;
	ma_result result = gl2d::stbVorbisDecodingBackendVTable.onInitMemory(nullptr, fileBytes.data(),
			fileBytes.size(), nullptr, nullptr, &reference);
	check("reference decode opens through onInitMemory", result == MA_SUCCESS);
	if (result != MA_SUCCESS) {
		std::printf("FAIL\n");
		return 1;
	}
	ma_uint32 channels = 0;
	ma_data_source_get_data_format(reference, nullptr, &channels, nullptr, nullptr, 0);
	std::vector<short> expected = decodeAll(reference, channels);
	gl2d::stbVorbisDecodingBackendVTable.onUninit(nullptr, reference, nullptr);
	check("reference decode produced samples", !expected.empty());

	ma_data_source* streamed = nullptr;
	cursor = 0;
	result = gl2d::stbVorbisDecodingBackendVTable.onInit(nullptr, onRead, onSeek, onTell, nullptr,
			nullptr, nullptr, &streamed);
	check("streamed decode opens through the generic onInit", result == MA_SUCCESS);
	if (result != MA_SUCCESS) {
		std::printf("FAIL\n");
		return 1;
	}

	/*
	 * The whole point: everything onInit read the file through is gone by now, and the heap has
	 * moved on. A decoder that kept a pointer into onInit's own scratch buffer decodes garbage (or
	 * crashes) here; one that took ownership of those bytes decodes exactly the reference.
	 */
	churnHeap();

	std::vector<short> actual = decodeAll(streamed, channels);
	gl2d::stbVorbisDecodingBackendVTable.onUninit(nullptr, streamed, nullptr);

	check("streamed decode yields as many samples as the reference", actual.size() == expected.size());
	check("streamed decode is sample-for-sample identical to the reference",
			actual.size() == expected.size() && std::memcmp(actual.data(), expected.data(),
					actual.size() * sizeof(short)) == 0);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
