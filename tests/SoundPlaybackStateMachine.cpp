#include "gl2d/AudioEngine.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <chrono>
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

	auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	if (!buffer->isValid()) {
		std::printf("SKIP: assets/test-tone.wav failed to decode\n");
		return 77;
	}

	gl2d::Sound sound(engine, buffer);
	check("Sound built from a valid buffer", sound.isValid());
	check("starts Stopped", sound.getStatus() == gl2d::SoundSource::Status::Stopped);
	check("starts at offset 0", sound.getPlayingOffset() == gl2d::Time::Zero);

	sound.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	check("play() reaches Playing", sound.getStatus() == gl2d::SoundSource::Status::Playing);
	check("offset has advanced while playing", sound.getPlayingOffset().asSeconds() > 0.0f);

	/*
	 * miniaudio's underlying stop primitive does not reset the playback cursor on its own -- it is
	 * what backs pause() -- so this is the one nuance worth locking down: pause() must keep the
	 * offset, stop() must reset it, matching SFML's contract for the two verbs.
	 */
	gl2d::Time offsetBeforePause = sound.getPlayingOffset();
	sound.pause();
	check("pause() reaches Paused", sound.getStatus() == gl2d::SoundSource::Status::Paused);
	check("pause() keeps a non-zero offset", sound.getPlayingOffset().asSeconds() > 0.0f);
	check("pause() does not rewind the offset",
			sound.getPlayingOffset().asSeconds() >= offsetBeforePause.asSeconds() - 0.01f);

	sound.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	check("play() after pause() resumes rather than restarting",
			sound.getPlayingOffset().asSeconds() >= offsetBeforePause.asSeconds());

	sound.stop();
	check("stop() reaches Stopped", sound.getStatus() == gl2d::SoundSource::Status::Stopped);
	check("stop() resets the offset to zero", sound.getPlayingOffset() == gl2d::Time::Zero);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
