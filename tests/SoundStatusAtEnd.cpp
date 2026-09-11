#include "gl2d/AudioEngine.hpp"
#include "gl2d/Music.hpp"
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

/** Waits for playback to leave Playing, up to `deadlineMs`. Returns false if it never did. */
static bool waitForEnd(gl2d::SoundSource& source, int deadlineMs) {
	for (int waited = 0; waited < deadlineMs; waited += 10) {
		if (source.getStatus() != gl2d::SoundSource::Status::Playing) {
			return true;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	return false;
}

/*
 * SoundPlaybackStateMachine.cpp covers the three states as the caller drives them: play/pause/stop.
 * The state nobody drives is the one this covers -- playback simply running out. miniaudio stops
 * the sound itself at that point but leaves the cursor sitting at the end, so deriving the status
 * from the cursor alone reported Paused for a sound that had finished. That is not a cosmetic
 * mislabel: Paused promises the next play() resumes where it left off, and this one restarts from
 * the beginning, so a caller polling for "finished" never sees it and a caller trusting Paused
 * gets the opposite of what it asked for.
 */
static void checkRunsToEnd(gl2d::SoundSource& source, const char* label) {
	char what[80];

	source.play();
	std::snprintf(what, sizeof(what), "%s: reaches Playing", label);
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	check(what, source.getStatus() == gl2d::SoundSource::Status::Playing);

	std::snprintf(what, sizeof(what), "%s: playback ends within the fixture's duration", label);
	check(what, waitForEnd(source, 3000));

	std::snprintf(what, sizeof(what), "%s: running to the end reports Stopped, not Paused", label);
	check(what, source.getStatus() == gl2d::SoundSource::Status::Stopped);

	/* The behavioural half of the same claim: Stopped is the honest label precisely because the
	 * next play() starts over rather than resuming. */
	source.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	std::snprintf(what, sizeof(what), "%s: play() after the end restarts from the beginning", label);
	check(what, source.getPlayingOffset().asSeconds() < 0.5f);
	source.stop();
}

int main() {
	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}

	/* Silent: this measures reported state, not audio, and it plays every fixture to its end
	 * twice -- no reason to make whoever runs the suite listen to it. */
	engine.setVolume(0.0f);

	auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
	if (!buffer->isValid()) {
		std::printf("SKIP: assets/test-tone.wav failed to decode\n");
		return 77;
	}

	gl2d::Sound sound(engine, buffer);
	check("Sound built from a valid buffer", sound.isValid());
	checkRunsToEnd(sound, "Sound");

	/* Same base class, but a streaming decoder rather than a buffer ref underneath. */
	gl2d::Music music(engine, "assets/test-tone.ogg");
	check("Music opened for streaming", music.isValid());
	checkRunsToEnd(music, "Music");

	/* Guard the other direction: an at-end shortcut must not swallow a genuine pause partway. */
	sound.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	sound.pause();
	check("pausing partway still reports Paused", sound.getStatus() == gl2d::SoundSource::Status::Paused);
	check("pausing partway keeps a non-zero offset", sound.getPlayingOffset().asSeconds() > 0.0f);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
