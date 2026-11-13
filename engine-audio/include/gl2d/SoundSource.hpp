#ifndef SOUNDSOURCE_HPP_
#define SOUNDSOURCE_HPP_

#include "gl2d/AudioApiExport.hpp"

#include "gl2d/Time.hpp"

#include <array>

struct ma_engine;
struct ma_sound;

namespace gl2d {

class AudioEngine;

/**
 * @brief Shared playback controls for `Sound` and `Music`.
 *
 * `Sound` and `Music` are two concrete, simultaneously-existing types with an identical control
 * surface (volume/pitch/looping/play/pause/stop/status/offset) that differ only in how they build
 * their underlying `ma_sound` -- from a shared, fully-decoded `SoundBuffer`, or by streaming a file
 * directly. That shared surface is what this base exists for, the same reasoning that justifies
 * `Drawable` as an interface elsewhere in this project: a real, not hypothetical, second
 * implementation. Unlike `Drawable`, there is nothing for either derived class to override --
 * every method here has one real, non-virtual implementation operating on the protected `sound`.
 *
 * Volume, pitch and looping belong to the source, not to its `ma_sound`: they are kept here and
 * reapplied to every `ma_sound` a derived class builds (see `applySettings`), so they
 * survive `Sound::setBuffer` rebuilding it, and read back as set even on an invalid source. The
 * same is true of every spatialization property below (`setSpatializationEnabled`, `setPosition`,
 * `setRelativeToListener`, `setMinDistance`/`setMaxDistance`, `setAttenuation`): both `Sound` and
 * `Music` build their `ma_sound` with `MA_SOUND_FLAG_NO_SPATIALIZATION` (spatializing a stereo
 * file folds its channels down to a single point source and re-pans them, destroying the stereo
 * image -- exactly what a music bed or a pre-mixed stereo effect must not have happen to it), so a
 * freshly built `ma_sound` always starts unspatialized regardless of what this source was set to
 * before, and `applySettings` is what turns spatialization back on where it was asked for.
 *
 * Movable, not copyable, through the derived classes: the `ma_sound` lives on the heap and the mix
 * graph points at it rather than at the C++ object wrapping it, so a move only hands pointers over.
 * The base's own move operations are protected, so a `Sound` or `Music` cannot be sliced into a
 * bare `SoundSource`.
 *
 * Each derived class owns the teardown of `sound` itself (see `Sound`'s and `Music`'s destructors):
 * `Sound` has an extra buffer-reference object that must be torn down in a specific order relative
 * to `sound`, so this base's destructor deliberately does nothing.
 */
class GL2D_AUDIO_API SoundSource {
public:
	/**
	 * @brief Playback state.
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
	 * what backs `pause()` here -- so `stop()` additionally seeks to the first frame, so that stop
	 * resets to the start while pause keeps position.
	 */
	void stop();

	/**
	 * @brief Gets the current playback state.
	 *
	 * Computed from the underlying sound's playing/cursor state on every call rather than tracked
	 * as separate bookkeeping, so it can never drift out of sync with it.
	 *
	 * @return `Playing` while audio is being output; `Stopped` if at the beginning or if playback
	 * ran to the end on its own; `Paused` if paused partway through -- or if `setPlayingOffset`
	 * moved a stopped source away from the beginning, since the next `play()` then starts from that
	 * offset rather than from the beginning.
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
	 * @brief Enables or disables 3D spatialization for this source.
	 *
	 * Off by default (see the class documentation): a source only pans and attenuates with
	 * `setPosition`/distance from the `AudioEngine`'s listener once this is turned on. Meant for
	 * short, typically mono effects with a world position (footsteps, an explosion, an NPC's
	 * voice) -- never for background music or an already-mixed stereo effect, which this would
	 * fold down to a single panned point and lose their stereo image.
	 *
	 * @param enabled `true` to spatialize this source, `false` to play it dry.
	 */
	void setSpatializationEnabled(bool enabled);

	/**
	 * @brief Gets whether spatialization is enabled, as set with `setSpatializationEnabled`.
	 *
	 * @return `false` by default.
	 */
	bool isSpatializationEnabled() const;

	/**
	 * @brief Sets this source's position in world space.
	 *
	 * Only audible once spatialization is enabled (`setSpatializationEnabled`): the source is then
	 * panned and attenuated relative to the `AudioEngine`'s listener (`AudioEngine::setListenerPosition`),
	 * the same way SFML's `sf::SoundSource::setPosition` works against `sf::Listener`. `z` can be
	 * left at `0` for a purely 2D game, where only the X/Y difference to the listener matters.
	 *
	 * @param x World X coordinate.
	 * @param y World Y coordinate.
	 * @param z World Z coordinate, `0` by default.
	 */
	void setPosition(float x, float y, float z = 0.0f);

	/**
	 * @brief Gets the position set with `setPosition`.
	 *
	 * @return The position as `{x, y, z}`, `{0, 0, 0}` by default.
	 */
	std::array<float, 3> getPosition() const;

	/**
	 * @brief Sets whether `setPosition` is relative to the listener rather than an absolute world
	 * position.
	 *
	 * @param relative `true` if `setPosition` gives an offset from the listener, `false` (the
	 * default) if it gives an absolute world position.
	 */
	void setRelativeToListener(bool relative);

	/**
	 * @brief Gets whether this source is positioned relative to the listener.
	 *
	 * @return The value last passed to `setRelativeToListener`, `false` by default.
	 */
	bool isRelativeToListener() const;

	/**
	 * @brief Sets the distance under which this source is heard at full attenuation-model gain.
	 *
	 * @param distance The minimum distance, `1.0` by default; must stay below `setMaxDistance`'s
	 * value or attenuation has no effect at all.
	 */
	void setMinDistance(float distance);

	/**
	 * @brief Gets the minimum distance set with `setMinDistance`.
	 *
	 * @return The minimum distance, `1.0` by default.
	 */
	float getMinDistance() const;

	/**
	 * @brief Sets the distance beyond which this source stops attenuating further.
	 *
	 * @param distance The maximum distance, a very large value by default (effectively no upper
	 * bound); must stay above `setMinDistance`'s value or attenuation has no effect at all.
	 */
	void setMaxDistance(float distance);

	/**
	 * @brief Gets the maximum distance set with `setMaxDistance`.
	 *
	 * @return The maximum distance, a very large value by default.
	 */
	float getMaxDistance() const;

	/**
	 * @brief Sets how quickly this source fades out with distance, as in SFML's
	 * `sf::SoundSource::setAttenuation`.
	 *
	 * `0` means no distance attenuation at all (still panned, but at a constant volume); `1` (the
	 * default) is a physically-plausible inverse falloff; higher values fade out faster.
	 *
	 * @param attenuation The attenuation factor, `1.0` by default.
	 */
	void setAttenuation(float attenuation);

	/**
	 * @brief Gets the attenuation factor set with `setAttenuation`.
	 *
	 * @return The attenuation factor, `1.0` by default.
	 */
	float getAttenuation() const;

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
	 * The offset is kept here rather than reset on stop: seeking a stopped source and then calling
	 * `play()` starts from that offset. A stopped source moved away from the beginning this way
	 * reports `Status::Paused`, which is exactly what that state promises -- the next `play()` does
	 * not start from the beginning.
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

	/**
	 * @brief Takes over another source's `ma_sound` and settings.
	 *
	 * Leaves `other` invalid with a null `sound`, still bound to the same engine and keeping its
	 * settings, so it can be destroyed, or given a new sound, safely.
	 *
	 * @param other The source to take over.
	 */
	SoundSource(SoundSource&& other) noexcept;

	/**
	 * @brief Takes over another source's `ma_sound` and settings.
	 *
	 * Does not release this source's own `sound` first -- the derived class, which alone knows how
	 * to tear it down, must have done so before calling this.
	 *
	 * @param other The source to take over.
	 * @return This source.
	 */
	SoundSource& operator=(SoundSource&& other) noexcept;

	/** @brief The native handle derived classes build their `ma_sound` from -- the one seam that
	 * reaches into `AudioEngine` without making `ma_engine*` part of any public API. */
	ma_engine* nativeEngine() const;

	/**
	 * @brief Pushes the stored volume, pitch, looping flag and spatialization settings onto `sound`.
	 *
	 * Derived classes call it right after building a `ma_sound`, which always starts from
	 * miniaudio's defaults -- this is what keeps those settings across `Sound::setBuffer`.
	 */
	void applySettings();

	AudioEngine* engine;
	ma_sound* sound = nullptr;
	bool valid = false;

private:
	float volume = 1.0f;
	float pitch = 1.0f;
	bool looping = false;
	bool spatializationEnabled = false;
	float positionX = 0.0f;
	float positionY = 0.0f;
	float positionZ = 0.0f;
	bool relativeToListener = false;
	float minDistance = 1.0f;
	float maxDistance = 3.402823466e+38f; /* MA_FLT_MAX, without pulling <miniaudio.h> into this header. */
	float attenuation = 1.0f;
};

} /* namespace gl2d */

#endif /* SOUNDSOURCE_HPP_ */
