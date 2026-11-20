#include "PreciseSleep.hpp"

#include <chrono>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace gl2d {

/** @brief Last stretch of every wait, spent spinning rather than asleep, in seconds. */
static constexpr double SPIN_MARGIN = 0.0015;

#ifdef _WIN32

/**
 * @brief Owns the high-resolution waitable timer for the lifetime of the process.
 */
class HighResolutionTimer {
public:
	HighResolutionTimer() :
			handle(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
					TIMER_ALL_ACCESS)) {
	}

	~HighResolutionTimer() {
		if (handle) {
			CloseHandle(handle);
		}
	}

	HighResolutionTimer(const HighResolutionTimer&) = delete;
	HighResolutionTimer& operator=(const HighResolutionTimer&) = delete;

	/**
	 * @brief Sleeps through the timer.
	 *
	 * @param seconds Duration to wait.
	 * @return `false` if the system has no high-resolution timer or the wait could not be armed.
	 */
	bool wait(double seconds) const {
		if (!handle) {
			return false;
		}

		/* Negative means relative, in 100 ns units. */
		LARGE_INTEGER dueTime;
		dueTime.QuadPart = -static_cast<LONGLONG>(seconds * 1.0e7);
		if (!SetWaitableTimer(handle, &dueTime, 0, nullptr, nullptr, FALSE)) {
			return false;
		}

		WaitForSingleObject(handle, INFINITE);
		return true;
	}

private:
	HANDLE handle;
};

#endif

/**
 * @brief Sleeps through the OS, as precisely as the platform lets it.
 *
 * @param seconds Duration to wait.
 */
static void sleepCoarsely(double seconds) {
#ifdef _WIN32
	static const HighResolutionTimer timer;
	if (timer.wait(seconds)) {
		return;
	}

	/* No high-resolution timer: sleep_for rounds up to the ~15 ms system tick, so only sleep what
	 * that rounding cannot overshoot and leave the rest to the spin. */
	constexpr double SYSTEM_TICK = 0.016;
	if (seconds > SYSTEM_TICK) {
		std::this_thread::sleep_for(std::chrono::duration<double>(seconds - SYSTEM_TICK));
	}
#else
	std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
#endif
}

void sleepPrecisely(double seconds) {
	if (seconds <= 0.0) {
		return;
	}

	using Clock = std::chrono::steady_clock;
	Clock::time_point deadline = Clock::now()
			+ std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));

	if (seconds > SPIN_MARGIN) {
		sleepCoarsely(seconds - SPIN_MARGIN);
	}

	while (Clock::now() < deadline) {
		std::this_thread::yield();
	}
}

} /* namespace gl2d */
