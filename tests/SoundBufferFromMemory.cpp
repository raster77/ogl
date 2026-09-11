#include "gl2d/SoundBuffer.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static std::vector<unsigned char> readFile(const char* path) {
	std::vector<unsigned char> bytes;
	std::FILE* file = std::fopen(path, "rb");
	if (file == nullptr) {
		return bytes;
	}
	std::fseek(file, 0, SEEK_END);
	bytes.resize(static_cast<std::size_t>(std::ftell(file)));
	std::fseek(file, 0, SEEK_SET);
	if (std::fread(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
		bytes.clear();
	}
	std::fclose(file);
	return bytes;
}

/*
 * Two claims per fixture, and both are needed. The absolute one -- mono, 44.1kHz, one second, the
 * known properties of the fixtures -- is what actually pins the decode; the relative one is that
 * the in-memory path agrees with the file path. Comparing the two paths alone would prove almost
 * nothing, since a mistake shared by both (they funnel into the same adoptDecodedFrames) keeps them
 * agreeing with each other while both are wrong -- verified by swapping that function's channel and
 * sample-rate arguments, which the relative checks alone did not notice.
 */
static void checkMatchesFile(const char* path, const char* label) {
	std::vector<unsigned char> bytes = readFile(path);
	char what[80];

	std::snprintf(what, sizeof(what), "%s: fixture readable", label);
	check(what, !bytes.empty());
	if (bytes.empty()) {
		return;
	}

	gl2d::SoundBuffer fromFile(path);
	gl2d::SoundBuffer fromMemory(bytes.data(), bytes.size());

	std::snprintf(what, sizeof(what), "%s: decodes from memory", label);
	check(what, fromMemory.isValid());

	std::snprintf(what, sizeof(what), "%s: channel count is 1 (mono fixture), got %u", label,
			fromMemory.getChannelCount());
	check(what, fromMemory.getChannelCount() == 1);
	std::snprintf(what, sizeof(what), "%s: sample rate is 44100 Hz, got %u", label,
			fromMemory.getSampleRate());
	check(what, fromMemory.getSampleRate() == 44100);
	std::snprintf(what, sizeof(what), "%s: duration is close to 1.0s, got %.3fs", label,
			static_cast<double>(fromMemory.getDuration().asSeconds()));
	check(what, std::fabs(fromMemory.getDuration().asSeconds() - 1.0f) < 0.05f);

	std::snprintf(what, sizeof(what), "%s: same channel count as from file (%u)", label,
			fromFile.getChannelCount());
	check(what, fromMemory.getChannelCount() == fromFile.getChannelCount());
	std::snprintf(what, sizeof(what), "%s: same sample rate as from file (%u Hz)", label,
			fromFile.getSampleRate());
	check(what, fromMemory.getSampleRate() == fromFile.getSampleRate());
	std::snprintf(what, sizeof(what), "%s: same duration as from file", label);
	check(what, std::fabs(fromMemory.getDuration().asSeconds() - fromFile.getDuration().asSeconds()) < 0.001f);
}

int main() {
	/*
	 * No AudioEngine/playback device needed, like the other two SoundBuffer tests: decoding is
	 * independent of any device. Never skips.
	 *
	 * Covers the in-memory constructor, which is the only path in the module that reaches the
	 * stb_vorbis bridge's onInitMemory in production -- SoundBufferOggDecoding.cpp and
	 * MusicStreaming.cpp both land on the generic onInit instead (see their notes), so without this
	 * one that vtable entry ships unexercised by anything but the reference decode inside
	 * VorbisDecoderBufferLifetime.cpp.
	 */
	checkMatchesFile("assets/test-tone.wav", "wav");
	checkMatchesFile("assets/test-tone.ogg", "ogg");

	/*
	 * The lifetime question this constructor raises. stb_vorbis_open_memory keeps raw pointers into
	 * whatever it is handed rather than copying it -- the trap behind the bug
	 * VorbisDecoderBufferLifetime.cpp covers -- but here the decode runs to completion inside the
	 * constructor, so the caller's bytes are free the moment it returns. This pins that contract:
	 * the source is scribbled over and released, and the buffer must be unaffected.
	 *
	 * What it can prove from outside the class is the reported format, not the samples themselves
	 * (those are private, reachable only through Sound). Run this under ASan for the stronger
	 * statement -- a buffer still reading the freed source would be caught there.
	 */
	std::vector<unsigned char> bytes = readFile("assets/test-tone.ogg");
	auto owned = std::make_unique<gl2d::SoundBuffer>(bytes.data(), bytes.size());
	check("buffer built from a caller-owned block is valid", owned->isValid());
	check("that buffer reports the fixture's own sample rate", owned->getSampleRate() == 44100);
	uint32_t sampleRateBefore = owned->getSampleRate();
	float durationBefore = owned->getDuration().asSeconds();

	std::memset(bytes.data(), 0xCD, bytes.size());
	bytes.clear();
	bytes.shrink_to_fit();

	check("survives the source bytes being scribbled and released",
			owned->isValid() && owned->getSampleRate() == sampleRateBefore);
	check("still reports the same duration afterwards",
			std::fabs(owned->getDuration().asSeconds() - durationBefore) < 0.001f);

	/* Degenerate inputs must leave the buffer invalid rather than crash, matching what the path
	 * constructor does with a missing file. */
	gl2d::SoundBuffer none(nullptr, 0);
	check("a null pointer leaves the buffer invalid", !none.isValid());

	std::vector<unsigned char> ogg = readFile("assets/test-tone.ogg");
	gl2d::SoundBuffer emptyRange(ogg.data(), 0);
	check("a zero size leaves the buffer invalid", !emptyRange.isValid());

	gl2d::SoundBuffer truncated(ogg.data(), ogg.size() / 8);
	check("a truncated block leaves the buffer invalid", !truncated.isValid());

	std::vector<unsigned char> garbage(4096, 0x5A);
	gl2d::SoundBuffer notAudio(garbage.data(), garbage.size());
	check("a block that is not audio at all leaves the buffer invalid", !notAudio.isValid());

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
