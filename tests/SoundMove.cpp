#include "gl2d/AudioEngine.hpp"
#include "gl2d/Music.hpp"
#include "gl2d/Sound.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void wait(int milliseconds) {
	std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

int main() {
	/*
	 * Deleting the copy operations had deleted the implicit moves with them, so a Sound could not go
	 * into a std::vector and callers wrapped it in optional/unique_ptr. A move only hands pointers
	 * over -- the ma_sound and its buffer ref are on the heap, and the mix graph points at them, not
	 * at the C++ wrapper -- which is what this checks the hard way: the moved-from object is
	 * destroyed *while the target is playing*, and the target must keep playing.
	 */
	static_assert(std::is_nothrow_move_constructible_v<gl2d::Sound>);
	static_assert(std::is_nothrow_move_assignable_v<gl2d::Sound>);
	static_assert(std::is_nothrow_move_constructible_v<gl2d::Music>);
	static_assert(std::is_nothrow_move_assignable_v<gl2d::Music>);
	static_assert(!std::is_copy_constructible_v<gl2d::Sound>);
	static_assert(!std::is_copy_constructible_v<gl2d::Music>);

	gl2d::AudioEngine engine;
	if (!engine.isValid()) {
		std::printf("SKIP: no audio playback device available\n");
		return 77;
	}
	auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.ogg");
	if (!buffer->isValid()) {
		std::printf("SKIP: assets/test-tone.ogg failed to decode\n");
		return 77;
	}

	/* Move construction mid-playback, source destroyed while the target plays. */
	std::unique_ptr<gl2d::Sound> source = std::make_unique<gl2d::Sound>(engine, buffer);
	source->setVolume(0.3f);
	source->setLooping(true);
	source->play();
	wait(100);
	gl2d::Sound target(std::move(*source));
	check("moved-from sound is invalid", !source->isValid());
	check("moved-from sound drops its buffer", source->getBuffer() == nullptr);
	source.reset();
	check("target is valid", target.isValid());
	check("target keeps the buffer", target.getBuffer() == buffer);
	check("target keeps the volume", std::fabs(target.getVolume() - 0.3f) < 1e-6f);
	check("target keeps looping", target.isLooping());
	gl2d::Time before = target.getPlayingOffset();
	wait(150);
	check("target still playing after the source died", target.getStatus() == gl2d::SoundSource::Status::Playing);
	check("target's offset kept advancing", target.getPlayingOffset().asSeconds() > before.asSeconds());

	/* Move assignment over a sound that is itself playing: it is released, the other taken over. */
	gl2d::Sound other(engine, buffer);
	other.play();
	wait(50);
	other = std::move(target);
	check("move-assigned sound is valid and playing",
			other.isValid() && other.getStatus() == gl2d::SoundSource::Status::Playing);
	check("move-assigned-from sound is invalid", !target.isValid());
	gl2d::Sound& alias = other; /* through a reference: GCC warns on a literal `x = std::move(x)` */
	other = std::move(alias);
	check("self-move-assignment leaves it playing", other.getStatus() == gl2d::SoundSource::Status::Playing);
	other.stop();

	/* A moved-from Sound is reusable through setBuffer. */
	target.setBuffer(buffer);
	check("moved-from sound revived by setBuffer", target.isValid());

	/* What the move was for: sounds in a vector, surviving reallocation while playing. */
	std::vector<gl2d::Sound> sounds;
	for (int i = 0; i < 8; ++i) {
		sounds.emplace_back(engine, buffer);
		sounds.back().setVolume(0.1f);
		sounds.back().setLooping(true);
		sounds.back().play();
	}
	wait(100);
	bool allPlaying = true;
	for (const gl2d::Sound& sound : sounds) {
		allPlaying = allPlaying && sound.isValid() && sound.getStatus() == gl2d::SoundSource::Status::Playing;
	}
	check("8 sounds in a reallocating vector all still play", allPlaying);
	sounds.erase(sounds.begin());
	check("erase shifts the rest by move, still playing",
			sounds.size() == 7 && sounds.front().getStatus() == gl2d::SoundSource::Status::Playing);
	sounds.clear();

	/* Music: same contract. */
	auto music = std::make_unique<gl2d::Music>(engine, "assets/test-tone.ogg");
	if (!music->isValid()) {
		check("assets/test-tone.ogg opens as Music", false);
	} else {
		music->setLooping(true);
		music->play();
		wait(100);
		gl2d::Music movedMusic(std::move(*music));
		check("moved-from music is invalid", !music->isValid());
		music.reset();
		wait(150);
		check("moved music still plays after the source died",
				movedMusic.getStatus() == gl2d::SoundSource::Status::Playing);

		gl2d::Music assigned(engine, "assets/test-tone.wav");
		assigned.play();
		assigned = std::move(movedMusic);
		check("move-assigned music is valid and playing",
				assigned.isValid() && assigned.getStatus() == gl2d::SoundSource::Status::Playing);
		check("move-assigned music keeps looping", assigned.isLooping());
		assigned.stop();
	}

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
