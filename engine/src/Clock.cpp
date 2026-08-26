#include "gl2d/Clock.hpp"

namespace gl2d {

Clock::Clock() : startTime(std::chrono::steady_clock::now()) {
}

Time Clock::getElapsedTime() const {
	auto elapsed = std::chrono::steady_clock::now() - startTime;
	return Time::microseconds(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
}

Time Clock::restart() {
	auto now = std::chrono::steady_clock::now();
	auto elapsed = now - startTime;
	startTime = now;
	return Time::microseconds(std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count());
}

} /* namespace gl2d */
