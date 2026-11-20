#ifndef PRECISESLEEP_HPP_
#define PRECISESLEEP_HPP_

namespace gl2d {

/**
 * @brief Blocks the calling thread for `seconds`, accurate to well under a millisecond.
 *
 * `std::this_thread::sleep_for` is only as precise as the OS timer: about 15 ms on Windows by default,
 * which makes a frame limiter built on it land anywhere between 30 and 60 fps for a 60 fps target.
 * This sleeps most of the interval (on Windows through a high-resolution waitable timer where the
 * system has one) and spins, yielding, for the last 1.5 ms.
 *
 * Internal to the engine (the frame limiter in `RenderWindow::display`); not part of the public API.
 *
 * @param seconds Duration to wait; nothing happens if it is zero or negative.
 */
void sleepPrecisely(double seconds);

} /* namespace gl2d */

#endif /* PRECISESLEEP_HPP_ */
