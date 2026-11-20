#ifndef TIME_HPP_
#define TIME_HPP_

#include <compare>
#include <cstdint>

namespace gl2d {

/**
 * @brief A time interval.
 *
 * Stored internally as whole microseconds so repeated round-trips between units don't accumulate
 * floating-point drift; `asSeconds`/`asMilliseconds`/`asMicroseconds` convert out to whichever
 * representation the caller needs.
 */
class Time {
public:
	/**
	 * @brief Builds a zero-length time interval, equivalent to `Time::Zero`.
	 */
	constexpr Time() = default;

	/**
	 * @brief Converts this interval to seconds.
	 *
	 * @return The interval in seconds.
	 */
	constexpr float asSeconds() const {
		return static_cast<float>(microsecondsValue) / 1000000.0f;
	}

	/**
	 * @brief Converts this interval to whole milliseconds, truncating any remainder.
	 *
	 * @return The interval in milliseconds.
	 */
	constexpr int32_t asMilliseconds() const {
		return static_cast<int32_t>(microsecondsValue / 1000);
	}

	/**
	 * @brief Converts this interval to whole microseconds.
	 *
	 * @return The interval in microseconds.
	 */
	constexpr int64_t asMicroseconds() const {
		return microsecondsValue;
	}

	/**
	 * @brief Builds a time interval from a number of seconds.
	 *
	 * @param amount Interval length, in seconds. NaN gives a zero interval; a value past the
	 * `int64_t` microsecond range saturates (converting it directly would be undefined).
	 * @return The equivalent `Time`.
	 */
	static constexpr Time seconds(float amount) {
		float micro = amount * 1000000.0f;
		if (!(micro == micro)) {
			return Time(0);
		}
		/* 2^63, exactly representable as a float: the first value that no longer fits an int64_t. */
		if (micro >= 9223372036854775808.0f) {
			return Time(INT64_MAX);
		}
		if (micro <= -9223372036854775808.0f) {
			return Time(INT64_MIN);
		}
		return Time(static_cast<int64_t>(micro));
	}

	/**
	 * @brief Builds a time interval from a number of milliseconds.
	 *
	 * @param amount Interval length, in milliseconds.
	 * @return The equivalent `Time`.
	 */
	static constexpr Time milliseconds(int32_t amount) {
		return Time(static_cast<int64_t>(amount) * 1000);
	}

	/**
	 * @brief Builds a time interval from a number of microseconds.
	 *
	 * @param amount Interval length, in microseconds.
	 * @return The equivalent `Time`.
	 */
	static constexpr Time microseconds(int64_t amount) {
		return Time(amount);
	}

	/**
	 * @brief Adds two time intervals.
	 *
	 * @param other Interval to add.
	 * @return The sum, exact to the microsecond.
	 */
	constexpr Time operator+(const Time& other) const {
		return Time(microsecondsValue + other.microsecondsValue);
	}

	/**
	 * @brief Subtracts two time intervals.
	 *
	 * @param other Interval to subtract.
	 * @return The difference, exact to the microsecond; negative if `other` is longer than this.
	 */
	constexpr Time operator-(const Time& other) const {
		return Time(microsecondsValue - other.microsecondsValue);
	}

	/**
	 * @brief Adds another interval to this one in place.
	 *
	 * @param other Interval to add.
	 * @return A reference to this interval, for chaining.
	 */
	constexpr Time& operator+=(const Time& other) {
		microsecondsValue += other.microsecondsValue;
		return *this;
	}

	/**
	 * @brief Subtracts another interval from this one in place.
	 *
	 * @param other Interval to subtract.
	 * @return A reference to this interval, for chaining.
	 */
	constexpr Time& operator-=(const Time& other) {
		microsecondsValue -= other.microsecondsValue;
		return *this;
	}

	/**
	 * @brief Tells whether this interval is the same length as another.
	 *
	 * @param other Interval to compare against.
	 * @return `true` if both intervals are the same number of microseconds.
	 */
	constexpr bool operator==(const Time& other) const = default;

	/**
	 * @brief Orders this interval against another by length.
	 *
	 * @param other Interval to compare against.
	 * @return The three-way comparison result.
	 */
	constexpr auto operator<=>(const Time& other) const = default;

	/** @brief A zero-length time interval. */
	static const Time Zero;

private:
	constexpr explicit Time(int64_t microseconds) : microsecondsValue(microseconds) {
	}

	int64_t microsecondsValue = 0;
};

/* Constant-initialized, not dynamically initialized -- see Color.hpp for the same reasoning
 * applied to its named colors. */
inline constexpr Time Time::Zero = Time();

} /* namespace gl2d */

#endif /* TIME_HPP_ */
