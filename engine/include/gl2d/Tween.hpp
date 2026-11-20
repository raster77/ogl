#ifndef TWEEN_HPP_
#define TWEEN_HPP_

#include "gl2d/Color.hpp"
#include "gl2d/Easing.hpp"
#include "gl2d/Time.hpp"

#include <cstdint>

namespace gl2d {

/**
 * @brief Linearly interpolates between two values by a ratio, for any type supporting `+`, `-` and
 * scaling by a `float` -- `float`, `Vec2`, `Vec3` and `Vec4` all qualify as-is.
 *
 * @param start Value at `t == 0`.
 * @param end Value at `t == 1`.
 * @param t Interpolation ratio, not clamped: values outside [0, 1] extrapolate.
 * @return The interpolated value.
 */
template <typename T>
constexpr T lerp(const T& start, const T& end, float t) {
	return start + (end - start) * t;
}

/**
 * @brief Linearly interpolates between two colors channel-wise.
 *
 * A dedicated overload rather than an instantiation of the generic template above: `Color` stores
 * 8-bit channels with no `+`/`-`/scale operators of its own (unlike `Vec2`-family types, which are
 * already float vectors), so each channel is interpolated in `float` and rounded back down.
 *
 * @param start Color at `t == 0`.
 * @param end Color at `t == 1`.
 * @param t Interpolation ratio, clamped to [0, 1] since a channel outside that range would overflow
 * `uint8_t`, unlike the unclamped generic overload.
 * @return The interpolated color.
 */
constexpr Color lerp(const Color& start, const Color& end, float t) {
	float clamped = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);

	auto lerpChannel = [clamped](uint8_t startChannel, uint8_t endChannel) -> uint8_t {
		return static_cast<uint8_t>(static_cast<float>(startChannel)
				+ (static_cast<float>(endChannel) - static_cast<float>(startChannel)) * clamped + 0.5f);
	};

	return Color(lerpChannel(start.r, end.r), lerpChannel(start.g, end.g),
			lerpChannel(start.b, end.b), lerpChannel(start.a, end.a));
}

/**
 * @brief Interpolates a value of type `T` from a start to an end over a fixed duration, in the style
 * of a classic animation tween.
 *
 * Header-only, unlike most of gl2d's classes: it is a template, so there is no fixed set of
 * translation units to instantiate it in ahead of time the way `AnimatedSprite` is compiled once for
 * its own concrete type. Owns no timer of its own, matching `AnimatedSprite` -- the caller drives
 * playback by passing each frame's delta time to `update` and reads the interpolated value back with
 * `getValue`, typically to feed it straight into a `Transformable` setter (`setPosition`,
 * `setRotation`, `setScale`) or `RectangleShape`/`Sprite::setColor`. `T` must be a type `lerp` can be
 * called on -- `float`, `Vec2`, `Vec3`, `Vec4` and `Color` all qualify already.
 */
template <typename T>
class Tween {
public:
	/**
	 * @brief Builds a tween that goes nowhere: start and end both default-constructed, zero duration.
	 *
	 * Matches `AnimatedSprite`'s default constructor in spirit -- a placeholder to assign a real one
	 * over later, e.g. as a class member initialized before its owner knows the values to animate.
	 */
	Tween() : Tween(T{}, T{}, Time::Zero) {
	}

	/**
	 * @brief Builds a tween animating from a start value to an end value over a duration.
	 *
	 * Starts playing immediately, matching `AnimatedSprite`'s constructor -- call `pause()` right
	 * after if the tween should wait for an explicit `play()`.
	 *
	 * @param startValue Value at the beginning of the tween.
	 * @param endValue Value at the end of the tween.
	 * @param duration How long the tween takes to go from `startValue` to `endValue`. `Time::Zero` or
	 * negative completes the tween on the first `update` instead of animating it -- see `update` for
	 * why this diverges from `AnimatedSprite::setFrameTime`'s "no auto-advance" convention.
	 * @param easing Curve remapping linear progress before interpolating; defaults to `Easing::Linear`.
	 */
	Tween(T startValue, T endValue, Time duration, Easing easing = Easing::Linear) :
			startValue(startValue), endValue(endValue), currentValue(startValue), duration(duration),
			elapsed(Time::Zero), easingType(easing), looping(false), playing(true) {
	}

	/**
	 * @brief Advances playback by an elapsed time, updating the interpolated value.
	 *
	 * A no-op while paused/stopped. Progress is computed directly from the accumulated elapsed time
	 * rather than stepped incrementally, so a `deltaTime` far larger than the duration (a breakpoint, a
	 * stalled frame) still lands exactly where a smaller step would have, matching
	 * `AnimatedSprite::update`.
	 *
	 * A non-positive duration completes the tween immediately -- end value, `isPlaying()` false --
	 * rather than freezing it on the start value the way a non-positive `AnimatedSprite` frame time
	 * suspends auto-advance. The two degenerate cases genuinely differ: "hold on the current frame" is
	 * a useful state for a sprite, whereas a tween frozen at its start with `isPlaying()` stuck true
	 * hangs every caller that waits for it to finish before starting the next step. It is also
	 * reachable without asking for it, since `Time::seconds` truncates to whole microseconds and turns
	 * any computed duration below 1 us into `Time::Zero`. Looping does not change this: a zero-length
	 * lap has nothing to repeat.
	 *
	 * @param deltaTime Time elapsed since the last `update` call.
	 */
	void update(Time deltaTime) {
		if (!playing) {
			return;
		}

		if (duration <= Time::Zero) {
			currentValue = endValue;
			playing = false;
			return;
		}

		/* A negative delta would run the tween backwards and extrapolate past its start. */
		if (deltaTime > Time::Zero) {
			elapsed += deltaTime;
		}

		if (elapsed >= duration) {
			if (looping) {
				elapsed = Time::microseconds(elapsed.asMicroseconds() % duration.asMicroseconds());
			} else {
				elapsed = duration;
				playing = false;
			}
		}

		float t = elapsed.asSeconds() / duration.asSeconds();
		currentValue = lerp(startValue, endValue, applyEasing(easingType, t));
	}

	/**
	 * @brief Gets the current interpolated value.
	 *
	 * @return The value as of the last `update` call (or `startValue`, before the first one).
	 */
	const T& getValue() const {
		return currentValue;
	}

	/**
	 * @brief Sets whether playback restarts from the start value after reaching the end.
	 *
	 * @param newLooping `true` to loop, `false` to stop and hold on the end value (the default).
	 */
	void setLooping(bool newLooping) {
		looping = newLooping;
	}

	/**
	 * @brief Tells whether playback loops.
	 *
	 * @return `true` if looping.
	 */
	bool isLooping() const {
		return looping;
	}

	/**
	 * @brief Resumes advancing in `update`.
	 */
	void play() {
		playing = true;
	}

	/**
	 * @brief Stops advancing in `update`, holding on the current value.
	 */
	void pause() {
		playing = false;
	}

	/**
	 * @brief Pauses and rewinds playback to the start value.
	 */
	void stop() {
		playing = false;
		elapsed = Time::Zero;
		currentValue = startValue;
	}

	/**
	 * @brief Tells whether `update` is currently advancing the value.
	 *
	 * `false` after `pause`/`stop`, or after a non-looping tween reaches its end value. Matches
	 * `AnimatedSprite::isPlaying`'s convention of not distinguishing the two.
	 *
	 * @return `true` if playing.
	 */
	bool isPlaying() const {
		return playing;
	}

private:
	T startValue;
	T endValue;
	T currentValue;
	Time duration;
	Time elapsed;
	Easing easingType;
	bool looping;
	bool playing;
};

} /* namespace gl2d */

#endif /* TWEEN_HPP_ */
