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

	std::unique_ptr<gl2d::Sound> soundA;
	std::unique_ptr<gl2d::Sound> soundB;

	{
		/*
		 * Sound holds its SoundBuffer via std::shared_ptr, exactly like Sprite holds its
		 * Texture2D -- not a raw reference the caller must keep alive. This block's local
		 * shared_ptr goes out of scope first, before either Sound: only the two Sounds' own
		 * references keep the decoded samples alive past this point.
		 */
		auto buffer = std::make_shared<gl2d::SoundBuffer>("assets/test-tone.wav");
		if (!buffer->isValid()) {
			std::printf("SKIP: assets/test-tone.wav failed to decode\n");
			return 77;
		}
		soundA = std::make_unique<gl2d::Sound>(engine, buffer);
		soundB = std::make_unique<gl2d::Sound>(engine, buffer);
	}

	check("Sound A still valid after the local shared_ptr went out of scope", soundA->isValid());
	check("Sound B still valid after the local shared_ptr went out of scope", soundB->isValid());
	check("both Sounds still reference the same buffer", soundA->getBuffer() == soundB->getBuffer());
	check("the buffer itself is still valid (kept alive by the Sounds)", soundA->getBuffer()->isValid());

	soundA->play();
	soundB->play();
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	check("Sound A plays correctly from the surviving buffer", soundA->getStatus() == gl2d::SoundSource::Status::Playing);
	check("Sound B plays correctly from the surviving buffer", soundB->getStatus() == gl2d::SoundSource::Status::Playing);
	check("both report a sane, independent duration",
			std::fabs(soundA->getDuration().asSeconds() - 1.0f) < 0.05f
			&& std::fabs(soundB->getDuration().asSeconds() - 1.0f) < 0.05f);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
