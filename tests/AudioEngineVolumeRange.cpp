#include "gl2d/AudioEngine.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <cstdio>
#include <memory>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	engine.setVolume(0.0f);
	check("AudioEngine::setVolume(0.0) round-trips", engine.getVolume() == 0.0f);
	engine.setVolume(1.0f);
	check("AudioEngine::setVolume(1.0) round-trips", engine.getVolume() == 1.0f);

	auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	if (!buffer->isValid()) {
		std::printf("SKIP: assets/test-tone.wav failed to decode\n");
		return 77;
	}

	gl2d::Sound sound(engine, buffer);
	check("Sound built from a valid buffer", sound.isValid());

	sound.setVolume(0.0f);
	check("Sound::setVolume(0.0) round-trips", sound.getVolume() == 0.0f);
	sound.setVolume(1.0f);
	check("Sound::setVolume(1.0) round-trips", sound.getVolume() == 1.0f);
	sound.setVolume(2.0f);
	check("Sound::setVolume above 1.0 is passed through (miniaudio allows amplification)",
			sound.getVolume() == 2.0f);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
