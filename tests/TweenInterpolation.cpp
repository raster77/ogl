#include "gl2d/Color.hpp"
#include "gl2d/Easing.hpp"
#include "gl2d/Math.hpp"
#include "gl2d/Time.hpp"
#include "gl2d/Tween.hpp"

#include <cmath>
#include <cstdio>

int main() {
	int bad = 0;

	/* Linear float tween: halfway through the duration should read exactly the midpoint. */
	{
		gl2d::Tween<float> tween(0.0f, 10.0f, gl2d::Time::seconds(2.0f));
		tween.update(gl2d::Time::seconds(1.0f));
		if (std::fabs(tween.getValue() - 5.0f) > 1e-5f) {
			std::printf("FAIL: linear float tween not at midpoint (got %f)\n", tween.getValue());
			++bad;
		}
	}

	/* Vec2 tween interpolates both components together. */
	{
		gl2d::Tween<gl2d::Vec2> tween(gl2d::Vec2(0.0f, 0.0f), gl2d::Vec2(10.0f, -20.0f),
				gl2d::Time::seconds(1.0f));
		tween.update(gl2d::Time::seconds(0.25f));
		gl2d::Vec2 v = tween.getValue();
		if (std::fabs(v.x - 2.5f) > 1e-5f || std::fabs(v.y - (-5.0f)) > 1e-5f) {
			std::printf("FAIL: Vec2 tween at t=0.25 wrong (got %f, %f)\n", v.x, v.y);
			++bad;
		}
	}

	/* QuadIn starts slower than linear, QuadOut faster: both must still land exactly on the end
	 * value once the duration has fully elapsed. */
	{
		gl2d::Tween<float> quadIn(0.0f, 100.0f, gl2d::Time::seconds(1.0f), gl2d::Easing::QuadIn);
		quadIn.update(gl2d::Time::seconds(0.5f));
		if (!(quadIn.getValue() < 50.0f)) {
			std::printf("FAIL: QuadIn should trail linear at t=0.5 (got %f)\n", quadIn.getValue());
			++bad;
		}

		gl2d::Tween<float> quadOut(0.0f, 100.0f, gl2d::Time::seconds(1.0f), gl2d::Easing::QuadOut);
		quadOut.update(gl2d::Time::seconds(0.5f));
		if (!(quadOut.getValue() > 50.0f)) {
			std::printf("FAIL: QuadOut should lead linear at t=0.5 (got %f)\n", quadOut.getValue());
			++bad;
		}

		quadIn.update(gl2d::Time::seconds(0.5f));
		if (std::fabs(quadIn.getValue() - 100.0f) > 1e-4f || quadIn.isPlaying()) {
			std::printf("FAIL: QuadIn did not land exactly on end value / stop\n");
			++bad;
		}
	}

	/* Non-looping tween stops advancing once it reaches the end, holding the end value even if
	 * update is called again afterwards. */
	{
		gl2d::Tween<float> tween(0.0f, 1.0f, gl2d::Time::seconds(1.0f));
		tween.update(gl2d::Time::seconds(1.5f));
		if (tween.isPlaying() || std::fabs(tween.getValue() - 1.0f) > 1e-5f) {
			std::printf("FAIL: non-looping tween should stop exactly at end value\n");
			++bad;
		}
		tween.update(gl2d::Time::seconds(1.0f));
		if (std::fabs(tween.getValue() - 1.0f) > 1e-5f) {
			std::printf("FAIL: stopped tween drifted after another update\n");
			++bad;
		}
	}

	/* Looping tween wraps around and keeps playing, computed directly rather than stepped one lap
	 * at a time (see AnimatedSprite::update for the same idea). */
	{
		gl2d::Tween<float> tween(0.0f, 10.0f, gl2d::Time::seconds(1.0f));
		tween.setLooping(true);
		tween.update(gl2d::Time::seconds(2.25f));
		if (!tween.isPlaying() || std::fabs(tween.getValue() - 2.5f) > 1e-4f) {
			std::printf("FAIL: looping tween should wrap to t=0.25 (got %f, playing=%d)\n",
					tween.getValue(), tween.isPlaying());
			++bad;
		}
	}

	/* play/pause/stop mirror AnimatedSprite's semantics. */
	{
		gl2d::Tween<float> tween(0.0f, 10.0f, gl2d::Time::seconds(1.0f));
		tween.pause();
		tween.update(gl2d::Time::seconds(0.5f));
		if (std::fabs(tween.getValue() - 0.0f) > 1e-5f) {
			std::printf("FAIL: paused tween should not advance\n");
			++bad;
		}
		tween.play();
		tween.update(gl2d::Time::seconds(0.5f));
		if (std::fabs(tween.getValue() - 5.0f) > 1e-4f) {
			std::printf("FAIL: resumed tween should advance from where it paused\n");
			++bad;
		}
		tween.stop();
		if (tween.isPlaying() || std::fabs(tween.getValue() - 0.0f) > 1e-5f) {
			std::printf("FAIL: stop() should pause and rewind to start value\n");
			++bad;
		}
	}

	/* Color tween interpolates channel-wise, rounding to nearest (127.5 -> 128) rather than truncating. */
	{
		gl2d::Color c = gl2d::lerp(gl2d::Color(0, 0, 0, 0), gl2d::Color(255, 100, 50, 255), 0.5f);
		if (c.r != 128 || c.g != 50 || c.b != 25 || c.a != 128) {
			std::printf("FAIL: Color lerp at t=0.5 wrong (got %d, %d, %d, %d)\n", c.r, c.g, c.b, c.a);
			++bad;
		}
	}

	/* Unlike the generic overload, the Color one clamps t rather than extrapolating: a channel
	 * outside [0, 255] would be undefined behaviour on the way back through static_cast<uint8_t>,
	 * so t < 0 must read as the start color and t > 1 as the end color, exactly. */
	{
		gl2d::Color below = gl2d::lerp(gl2d::Color(10, 20, 30, 40), gl2d::Color(200, 210, 220, 230),
				-1.0f);
		if (below.r != 10 || below.g != 20 || below.b != 30 || below.a != 40) {
			std::printf("FAIL: Color lerp at t=-1 should clamp to start (got %d, %d, %d, %d)\n",
					below.r, below.g, below.b, below.a);
			++bad;
		}

		gl2d::Color above = gl2d::lerp(gl2d::Color(10, 20, 30, 40), gl2d::Color(200, 210, 220, 230),
				2.0f);
		if (above.r != 200 || above.g != 210 || above.b != 220 || above.a != 230) {
			std::printf("FAIL: Color lerp at t=2 should clamp to end (got %d, %d, %d, %d)\n", above.r,
					above.g, above.b, above.a);
			++bad;
		}
	}

	/* A non-positive duration completes on the first update instead of freezing on the start value:
	 * a tween stuck at its start with isPlaying() still true hangs anything that waits for it. */
	{
		gl2d::Tween<float> zero(3.0f, 7.0f, gl2d::Time::Zero);
		zero.update(gl2d::Time::seconds(0.016f));
		if (zero.isPlaying() || std::fabs(zero.getValue() - 7.0f) > 1e-5f) {
			std::printf("FAIL: zero-duration tween should complete at once (got %f, playing=%d)\n",
					zero.getValue(), zero.isPlaying());
			++bad;
		}

		/* Looping does not keep a zero-length lap alive -- there is nothing to repeat. */
		gl2d::Tween<float> looped(3.0f, 7.0f, gl2d::Time::seconds(-1.0f));
		looped.setLooping(true);
		looped.update(gl2d::Time::seconds(0.016f));
		if (looped.isPlaying() || std::fabs(looped.getValue() - 7.0f) > 1e-5f) {
			std::printf("FAIL: negative-duration looping tween should complete at once\n");
			++bad;
		}

		/* Still a no-op while paused, like any other duration. */
		gl2d::Tween<float> paused(3.0f, 7.0f, gl2d::Time::Zero);
		paused.pause();
		paused.update(gl2d::Time::seconds(0.016f));
		if (std::fabs(paused.getValue() - 3.0f) > 1e-5f) {
			std::printf("FAIL: paused zero-duration tween should not advance\n");
			++bad;
		}

		/* The case is reachable without asking for it: Time::seconds truncates to whole
		 * microseconds, so anything below 1 us becomes Time::Zero. */
		if (gl2d::Time::seconds(0.0000005f).asMicroseconds() != 0) {
			std::printf("FAIL: Time::seconds no longer truncates sub-microsecond values to zero\n");
			++bad;
		}
	}

	std::printf("%s\n", bad == 0 ? "PASS: Tween/Easing interpolation" : "FAIL");
	return bad == 0 ? 0 : 1;
}
