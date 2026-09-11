#include "gl2d/SoundBuffer.hpp"
#include <cmath>
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/* No AudioEngine/playback device needed -- SoundBuffer's one-shot decode is fully independent
	 * of any device (ma_decode_file takes a standalone ma_decoder_config). Never skips.
	 *
	 * This reaches the stb_vorbis bridge's *generic* onInit, not onInitFile: ma_decode_file goes
	 * through ma_decoder_init_vfs, which hands a custom backend abstract read/seek callbacks just
	 * as the resource manager's streaming path does. So this and MusicStreaming.cpp exercise the
	 * same opener from two directions rather than two different ones, and onInitFile is reached by
	 * nothing in the module. What this test does *not* catch on that shared path is a buffer whose
	 * lifetime is wrong -- decoding from freed memory usually still yields the right samples --
	 * which is what VorbisDecoderBufferLifetime.cpp is for. */

	gl2d::SoundBuffer buffer("assets/test-tone.ogg");
	check("assets/test-tone.ogg decodes through the stb_vorbis backend", buffer.isValid());
	check("channel count is 1 (mono fixture)", buffer.getChannelCount() == 1);
	check("sample rate is 44100 Hz", buffer.getSampleRate() == 44100);
	check("duration is close to 1.0s", std::fabs(buffer.getDuration().asSeconds() - 1.0f) < 0.05f);

	/* A vtable install that shadows or breaks miniaudio's own decoders is a real risk with a
	 * custom backend -- prove WAV still isn't touched by the vorbis bridge either. */
	gl2d::SoundBuffer wavBuffer("assets/test-tone.wav");
	check("WAV still decodes correctly alongside the vorbis backend", wavBuffer.isValid());

	gl2d::SoundBuffer corrupt("assets/corrupt-tone.ogg");
	check("a truncated/corrupt ogg file leaves the buffer invalid rather than crashing", !corrupt.isValid());

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
