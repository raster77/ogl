#include "gl2d/AudioEngine.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>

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

	auto wav = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	auto ogg = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.ogg");
	if (!wav->isValid() || !ogg->isValid()) {
		std::printf("SKIP: assets/test-tone.wav or .ogg failed to decode\n");
		return 77;
	}

	/*
	 * setBuffer rebuilds the ma_sound, and volume, pitch and looping used to live only in it: the
	 * new one came back at 1.0 / 1.0 / false. In SFML they belong to the source and survive a
	 * buffer change -- a footstep Sound switching buffer with the ground under it must not jump
	 * back to full volume.
	 */
	gl2d::Sound sound(engine, wav);
	sound.setVolume(0.25f);
	sound.setPitch(1.5f);
	sound.setLooping(true);
	sound.setBuffer(ogg);
	check("setBuffer rebuilds a valid sound", sound.isValid());
	check("setBuffer keeps the volume", std::fabs(sound.getVolume() - 0.25f) < 1e-6f);
	check("setBuffer keeps the pitch", std::fabs(sound.getPitch() - 1.5f) < 1e-6f);
	check("setBuffer keeps looping", sound.isLooping());

	/* Kept on the rebuilt ma_sound too, not just echoed back by the getters: a looping sound
	 * outlives its one-second buffer. */
	sound.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(1300));
	check("the rebuilt sound really loops", sound.getStatus() == gl2d::SoundSource::Status::Playing);
	sound.stop();

	/* An invalid Sound reads back what it was set to rather than miniaudio's 0 for a null sound,
	 * and hands it on once a valid buffer arrives. */
	gl2d::Sound empty(engine, nullptr);
	empty.setVolume(0.5f);
	check("invalid sound reports the volume it was set to", std::fabs(empty.getVolume() - 0.5f) < 1e-6f);
	check("invalid sound reports the default pitch", std::fabs(empty.getPitch() - 1.0f) < 1e-6f);
	empty.setBuffer(wav);
	check("setBuffer on an invalid sound makes it valid", empty.isValid());
	check("...and keeps the volume set while invalid", std::fabs(empty.getVolume() - 0.5f) < 1e-6f);

	/*
	 * Documented behaviour, not SFML's: seeking a stopped sound keeps the offset, so the sound
	 * reports Paused (the next play() does not start from the beginning) and play() starts there.
	 */
	gl2d::Sound seeker(engine, wav);
	seeker.setPlayingOffset(gl2d::Time::seconds(0.5f));
	check("seek on a stopped sound reports Paused", seeker.getStatus() == gl2d::SoundSource::Status::Paused);
	seeker.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	check("play() after that seek starts from the offset", seeker.getPlayingOffset().asSeconds() >= 0.5f);
	seeker.stop();

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
