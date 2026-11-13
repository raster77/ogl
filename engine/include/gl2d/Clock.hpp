#ifndef CLOCK_HPP_
#define CLOCK_HPP_

#include "gl2d/ApiExport.hpp"

#include "gl2d/Time.hpp"

#include <chrono>

namespace gl2d {

/**
 * @brief A stopwatch for measuring elapsed time.
 *
 * Backed by `std::chrono::steady_clock` rather than `glfwGetTime()`: a `Clock` then has no
 * dependency on GLFW being initialized, so it stays valid whether it is used before a
 * `RenderWindow` exists, after the last one is destroyed (`RenderWindow` ref-counts
 * `glfwInit`/`glfwTerminate` across instances), or never alongside a window at all.
 */
class GL2D_API Clock {
public:
	/**
	 * @brief Starts the clock running from now.
	 */
	Clock();

	/**
	 * @brief Reports how much time has elapsed since construction or the last `restart`, without
	 * resetting it.
	 *
	 * @return Elapsed time.
	 */
	Time getElapsedTime() const;

	/**
	 * @brief Restarts the clock from now.
	 *
	 * @return Elapsed time since construction or the last `restart`.
	 */
	Time restart();

private:
	std::chrono::steady_clock::time_point startTime;
};

} /* namespace gl2d */

#endif /* CLOCK_HPP_ */
