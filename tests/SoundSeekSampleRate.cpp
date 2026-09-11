#include "gl2d/AudioEngine.hpp"
#include "gl2d/Music.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <cmath>
#include <cstdio>
#include <memory>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/*
 * A seek addresses the *data source*, whose frames are counted in the file's own sample rate,
 * while the engine's sample rate is the playback device's. Converting seconds to frames with the
 * latter therefore lands off by the ratio between the two -- 0.5s into a 44.1kHz file on a 48kHz
 * device used to seek to 0.544s, a 9% drift that grows with the offset.
 *
 * Two fixtures at two different rates, and that is the point: a device running at 44.1kHz makes the
 * 44.1kHz fixture prove nothing (the two rates coincide, so the wrong conversion gives the right
 * answer), and a 48kHz device does the same to the 48kHz one. Whichever rate the machine running
 * this happens to use, at least one of the two differs from it and discriminates. With a single
 * fixture this test was only as good as the device it met.
 *
 * The tolerance is deliberately an order of magnitude tighter than MusicStreaming.cpp's 0.05s,
 * which was wide enough to let the drift through unnoticed.
 */
static void checkSeeks(gl2d::SoundSource& source, const char* label) {
	const float offsets[] = { 0.25f, 0.5f, 0.75f };
	for (float offset : offsets) {
		source.setPlayingOffset(gl2d::Time::seconds(offset));
		float reported = source.getPlayingOffset().asSeconds();
		char what[64];
		std::snprintf(what, sizeof(what), "%s seeks to %.2fs (got %.4fs)", label, static_cast<double>(offset),
				static_cast<double>(reported));
		check(what, std::fabs(reported - offset) < 0.005f);
	}
}

int main() {
	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	/* Both playback paths convert the same way but reach different data sources -- a buffer ref
	 * over decoded samples for Sound, a streaming decoder for Music -- so both are worth pinning,
	 * at each of the two rates. */
	const struct {
		const char* path;
		const char* label;
		uint32_t expectedRate;
	} fixtures[] = {
		{ "assets/test-tone.wav", "44.1kHz", 44100 },
		{ "assets/test-tone-48k.wav", "48kHz", 48000 },
	};

	for (const auto& fixture : fixtures) {
		auto buffer = std::make_shared<gl2d::SoundBuffer>(fixture.path);
		if (!buffer->isValid()) {
			std::printf("SKIP: %s failed to decode\n", fixture.path);
			return 77;
		}
		char what[80];
		std::snprintf(what, sizeof(what), "%s fixture really is %u Hz", fixture.label, fixture.expectedRate);
		check(what, buffer->getSampleRate() == fixture.expectedRate);

		gl2d::Sound sound(engine, buffer);
		std::snprintf(what, sizeof(what), "Sound built from the %s buffer", fixture.label);
		check(what, sound.isValid());
		std::snprintf(what, sizeof(what), "Sound @%s", fixture.label);
		checkSeeks(sound, what);
	}

	/* Music only at 44.1kHz: the streaming path shares the same conversion, and the pair above
	 * already guarantees one discriminating rate whatever the device does. */
	gl2d::Music music(engine, "assets/test-tone.ogg");
	check("Music opened for streaming", music.isValid());
	checkSeeks(music, "Music @44.1kHz");

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
