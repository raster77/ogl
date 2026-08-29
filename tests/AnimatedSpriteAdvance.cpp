/* Written while applying the minor point on `AnimatedSprite.cpp:119` of ../code-review.md: the
 * one-frame-at-a-time `while (elapsedInFrame >= frameTime)` loop, replaced by a division so a stall
 * of several seconds against a short frameTime costs the same as an ordinary tick.
 *
 * The rewrite must be *exactly* the old loop, not merely close to it -- one boundary in particular
 * is easy to get wrong, and this test caught it: landing exactly on the last frame of a non-looping
 * sequence does not end the animation (that frame still gets shown for its own frameTime), only
 * advancing past it does. So the bulk of this is a differential test against an oracle that runs the
 * original loop verbatim. */
#include "gl2d/Gl2d.hpp"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-70s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* The frame-advance logic exactly as it was before the rewrite. */
struct Oracle {
	std::size_t currentFrame = 0;
	int64_t elapsed = 0;
	bool playing = true;
	bool looping = true;
	int64_t frameTime = 0;
	std::size_t length = 0;

	void update(int64_t delta) {
		if (!playing || length == 0 || frameTime <= 0) {
			return;
		}
		elapsed += delta;
		while (elapsed >= frameTime) {
			elapsed -= frameTime;
			++currentFrame;
			if (currentFrame >= length) {
				if (looping) {
					currentFrame = 0;
				} else {
					currentFrame = length - 1;
					playing = false;
					elapsed = 0;
					break;
				}
			}
		}
	}
};

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("AnimatedSpriteAdvance", 64, 64));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md.
	 * AnimatedSprite needs a SpriteSheet, which needs a Texture2D, which needs a GL context -- even
	 * though nothing here actually draws. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	auto texture = std::make_shared<gl2d::Texture2D>(64, 64);

	auto makeSprite = [&](std::size_t length, bool looping, int64_t frameTimeUs) {
		auto sheet = std::make_shared<gl2d::SpriteSheet>(
				texture, 64 / static_cast<uint32_t>(length), 64);
		auto sprite = std::make_shared<gl2d::AnimatedSprite>(sheet);
		std::vector<std::size_t> frames;
		for (std::size_t i = 0; i < length; ++i) {
			frames.push_back(i);
		}
		sprite->setFrames(frames);
		sprite->setLooping(looping);
		sprite->setFrameTime(gl2d::Time::microseconds(frameTimeUs));
		return sprite;
	};

	/* --- Differential test against the original loop. --- */
	std::printf("Against an oracle running the original one-frame-at-a-time loop:\n");
	std::mt19937 rng(12345);
	int mismatches = 0;
	int transitions = 0;
	int stops = 0;

	for (int trial = 0; trial < 4000; ++trial) {
		std::size_t length = 1 + rng() % 8;
		bool looping = (rng() % 2) == 0;
		int64_t frameTimeUs = 1 + static_cast<int64_t>(rng() % 200000);

		auto sprite = makeSprite(length, looping, frameTimeUs);
		Oracle oracle;
		oracle.length = length;
		oracle.looping = looping;
		oracle.frameTime = frameTimeUs;

		for (int step = 0; step < 12; ++step) {
			/* A mix of ordinary deltas and multi-second stalls -- the case the bound exists for. */
			int64_t delta = (rng() % 4 == 0) ? static_cast<int64_t>(rng() % 20000000)
					: static_cast<int64_t>(rng() % 300000);
			std::size_t before = sprite->getCurrentFrame();
			bool wasPlaying = sprite->isPlaying();

			sprite->update(gl2d::Time::microseconds(delta));
			oracle.update(delta);

			if (sprite->getCurrentFrame() != before) ++transitions;
			if (wasPlaying && !sprite->isPlaying()) ++stops;
			if (sprite->getCurrentFrame() != oracle.currentFrame
					|| sprite->isPlaying() != oracle.playing) {
				++mismatches;
			}
		}
	}
	std::printf("  4000 sequences x 12 updates: %d frame transitions, %d end-of-animation stops\n",
			transitions, stops);
	check("every update matches the original loop, frame and playing state", mismatches == 0);

	/* --- The boundary the differential test caught, spelled out. --- */
	std::printf("\nEnd of a non-looping sequence (5 frames, 100ms each):\n");
	{
		auto sprite = makeSprite(5, false, 100000);
		sprite->update(gl2d::Time::microseconds(400000)); /* exactly onto the last frame */
		check("landing exactly on the last frame reaches it", sprite->getCurrentFrame() == 4);
		check("...and does not end the animation yet", sprite->isPlaying());

		sprite->update(gl2d::Time::microseconds(100000)); /* one frame past it */
		check("one more frame ends it", !sprite->isPlaying());
		check("...holding the last frame", sprite->getCurrentFrame() == 4);
	}

	/* --- Looping wraps by modulo, however many whole sequences the delta covers. --- */
	std::printf("\nLooping sequence (5 frames, 100ms each), from frame 0:\n");
	{
		auto sprite = makeSprite(5, true, 100000);
		sprite->update(gl2d::Time::microseconds(1200000)); /* 12 frames = 2 laps + 2 */
		check("12 frames of delta wraps to frame 2", sprite->getCurrentFrame() == 2);
		check("...still playing", sprite->isPlaying());

		sprite->update(gl2d::Time::microseconds(50000)); /* half a frame: no transition */
		check("a sub-frame delta leaves the frame alone", sprite->getCurrentFrame() == 2);

		sprite->update(gl2d::Time::microseconds(50000)); /* completing it */
		check("...and the leftover still carries into the next one", sprite->getCurrentFrame() == 3);
	}

	/* --- The point of the rewrite: cost no longer scales with deltaTime / frameTime. --- */
	std::printf("\nAn hour of elapsed time against a 1us frameTime:\n");
	{
		auto sprite = makeSprite(7, true, 1);
		auto start = std::chrono::steady_clock::now();
		sprite->update(gl2d::Time::seconds(3600.0f));
		double milliseconds = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - start).count();

		/* 3.6e9 iterations under the original loop; a division either way now. The threshold is
		 * deliberately loose -- it is separating "a handful of operations" from "billions", not
		 * measuring anything. */
		std::printf("  one update took %.4f ms (the old loop would have iterated 3.6e9 times)\n",
				milliseconds);
		check("update stays bounded", milliseconds < 50.0);
		check("...and still lands on the right frame", sprite->getCurrentFrame() == (3600000000LL) % 7);
	}

	if (failures == 0) {
		std::printf("\nALL TESTS PASSED\n");
		return 0;
	}
	std::printf("\n%d TEST(S) FAILED\n", failures);
	return 1;
}
