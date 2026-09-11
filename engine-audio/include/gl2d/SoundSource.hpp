#ifndef SOUNDSOURCE_HPP_
#define SOUNDSOURCE_HPP_

#include "gl2d/Time.hpp"

struct ma_engine;
struct ma_sound;

namespace gl2d {

class AudioEngine;

/**
 * @brief Shared playback controls for `Sound` and `Music`, in the style of SFML's
 * `sf::SoundSource`.
 *
 * `Sound` and `Music` are two concrete, simultaneously-existing types with an identical control
 * surface (volume/pitch/looping/play/pause/stop/status/offset) that differ only in how they build
 * their underlying `ma_sound` -- from a shared, fully-decoded `SoundBuffer`, or by streaming a file
 * directly. That shared surface is what this base exists for, the same reasoning that justifies
 * `Drawable` as an interface elsewhere in this project: a real, not hypothetical, second
 * implementation. Unlike `Drawable`, there is nothing for either derived class to override --
 * every method here has one real, non-virtual implementation operating on the protected `sound`.
 *
 * Each derived class owns the teardown of `sound` itself (see `Sound`'s and `Music`'s destructors):
 * `Sound` has an extra buffer-reference object that must be torn down in a specific order relative
 * to `sound`, so this base's destructor deliberately does nothing.
 */
class SoundSource {
public:
	/**
	 * @brief Playback state, in the style of SFML's `sf::SoundSource::Status`.
	 */
	enum class Status {
		/** @brief Not playing; the next `play()` starts from the beginning. */
		Stopped,

		/** @brief Not playing; the next `play()` resumes where it left off. */
		Paused,

		/** @brief Currently playing. */
		Playing
	};

	/**
	 * @brief Destroys this source.
	 *
	 * Deliberately does nothing to `sound`: each derived class tears its own down, since `Sound`
	 * has an extra buffer-reference object that must go in a specific order relative to it.
	 */
	virtual ~SoundSource() = default;

	SoundSource(const SoundSource&) = delete;
	SoundSource& operator=(const SoundSource&) = delete;

	/**
	 * @brief Tells whether the underlying sound was built successfully.
	 *
	 * @return `true` if this source can be played, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Starts or resumes playback.
	 *
	 * Resumes from the current offset -- from the beginning if stopped, or from where `pause()`
	 * left off.
	 */
	void play();

	/**
	 * @brief Pauses playback, keeping the current offset so a later `play()` resumes from it.
	 */
	void pause();

	/**
	 * @brief Stops playback and resets the offset to the beginning.
	 *
	 * miniaudio's underlying stop primitive does not reset the playback cursor on its own -- it is
	 * what backs `pause()` here -- so `stop()` additionally seeks to the first frame, to match
	 * SFML's "stop resets to the start, pause keeps position" contract.
	 */
	void stop();

	/**
	 * @brief Gets the current playback state.
	 *
	 * Computed from the underlying sound's playing/cursor state on every call rather than tracked
	 * as separate bookkeeping, so it can never drift out of sync with it.
	 *
	 * @return `Playing` while audio is being output; `Stopped` if at the beginning or if playback
	 * ran to the end on its own; `Paused` if paused partway through.
	 */
	Status getStatus() const;

	/**
	 * @brief Sets whether playback restarts from the beginning after reaching the end.
	 *
	 * @param looping `true` to loop, `false` to stop at the end.
	 */
	void setLooping(bool looping);

	/**
	 * @brief Gets whether looping is enabled.
	 *
	 * @return The value last passed to `setLooping`, `false` by default.
	 */
	bool isLooping() const;

	/**
	 * @brief Sets this source's volume.
	 *
	 * @param volume Linear amplitude multiplier; `1.0` is unity gain, `0.0` is silence.
	 */
	void setVolume(float volume);

	/**
	 * @brief Gets the volume set with `setVolume`.
	 *
	 * @return The linear amplitude multiplier, `1.0` by default.
	 */
	float getVolume() const;

	/**
	 * @brief Sets this source's pitch/playback speed multiplier.
	 *
	 * @param pitch `1.0` is the source's native pitch; values above/below speed up/slow down
	 * playback (and raise/lower its pitch with it).
	 */
	void setPitch(float pitch);

	/**
	 * @brief Gets the pitch set with `setPitch`.
	 *
	 * @return The pitch multiplier, `1.0` by default.
	 */
	float getPitch() const;

	/**
	 * @brief Gets the total playback duration.
	 *
	 * @return The duration, or `Time::Zero` if it could not be determined.
	 */
	Time getDuration() const;

	/**
	 * @brief Gets the current playback offset.
	 *
	 * @return The offset from the beginning, or `Time::Zero` if it could not be determined.
	 */
	Time getPlayingOffset() const;

	/**
	 * @brief Seeks to a playback offset.
	 *
	 * @param offset The offset from the beginning to seek to.
	 */
	void setPlayingOffset(Time offset);

protected:
	/**
	 * @brief Binds this source to the engine it will play through.
	 *
	 * Builds no `ma_sound`: that is the derived class's job, which is also what leaves this source
	 * invalid until the derived constructor says otherwise.
	 *
	 * @param engine The engine to play through; must outlive this source.
	 */
	explicit SoundSource(AudioEngine& engine);

	/** @brief The native handle derived classes build their `ma_sound` from -- the one seam that
	 * reaches into `AudioEngine` without making `ma_engine*` part of any public API. */
	ma_engine* nativeEngine() const;

	AudioEngine* engine;
	ma_sound* sound = nullptr;
	bool valid = false;
};

} /* namespace gl2d */

#endif /* SOUNDSOURCE_HPP_ */
