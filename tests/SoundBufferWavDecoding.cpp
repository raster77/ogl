#include "gl2d/SoundBuffer.hpp"
#include <cmath>
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/* No AudioEngine/playback device needed -- decoding is independent of the device, exactly like
	 * Texture2D needs only a GL context and not any other engine object. Never skips. */

	gl2d::SoundBuffer buffer("assets/test-tone.wav");
	check("assets/test-tone.wav decodes", buffer.isValid());
	check("channel count is 1 (mono fixture)", buffer.getChannelCount() == 1);
	check("sample rate is 44100 Hz", buffer.getSampleRate() == 44100);
	check("duration is close to 1.0s", std::fabs(buffer.getDuration().asSeconds() - 1.0f) < 0.01f);

	gl2d::SoundBuffer missing("assets/does-not-exist.wav");
	check("a missing file leaves the buffer invalid rather than crashing", !missing.isValid());
	check("an invalid buffer reports 0 channels", missing.getChannelCount() == 0);
	check("an invalid buffer reports Time::Zero duration", missing.getDuration() == gl2d::Time::Zero);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
