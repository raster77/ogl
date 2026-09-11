#include "gl2d/AudioEngine.hpp"
#include "gl2d/Music.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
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

	/*
	 * Streams assets/test-tone.ogg directly rather than fully decoding it -- this goes through
	 * AudioEngine's resource manager, which reaches the stb_vorbis bridge's generic onInit path
	 * (so does SoundBufferOggDecoding.cpp, by a different route -- see its own note). Proves the
	 * vtable registered on AudioEngine's *construction* is actually load-bearing for streaming,
	 * and not just the one SoundBuffer installs on its own decoder config.
	 */
	gl2d::Music music(engine, "assets/test-tone.ogg");
	check("Music opens assets/test-tone.ogg for streaming", music.isValid());
	check("duration is close to 1.0s", std::fabs(music.getDuration().asSeconds() - 1.0f) < 0.05f);
	check("starts Stopped", music.getStatus() == gl2d::SoundSource::Status::Stopped);

	music.play();
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	check("play() reaches Playing", music.getStatus() == gl2d::SoundSource::Status::Playing);
	check("offset has advanced while playing", music.getPlayingOffset().asSeconds() > 0.0f);

	/* Loose on purpose -- this only asks that seeking works at all. The 0.05s window here was once
	 * wide enough to hide a 0.044s sample-rate conversion drift; SoundSeekSampleRate.cpp is the
	 * test that pins the offset tightly enough to catch that. */
	music.setPlayingOffset(gl2d::Time::seconds(0.5f));
	check("seeking lands within tolerance of the requested offset",
			std::fabs(music.getPlayingOffset().asSeconds() - 0.5f) < 0.05f);

	music.stop();
	check("stop() resets the offset to zero", music.getPlayingOffset() == gl2d::Time::Zero);

	gl2d::Music missing(engine, "assets/does-not-exist.ogg");
	check("a missing file leaves the music invalid rather than crashing", !missing.isValid());

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
