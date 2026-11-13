#ifndef SOUND_HPP_
#define SOUND_HPP_

#include "gl2d/AudioApiExport.hpp"

#include "gl2d/SoundSource.hpp"

#include <memory>

namespace gl2d {

class AudioEngine;
class SoundBuffer;

/**
 * @brief Plays a `SoundBuffer`.
 *
 * Holds the buffer via `std::shared_ptr`, exactly like `Sprite` holds its `Texture2D`
 * (`std::shared_ptr<Texture2D>`) rather than a raw reference the caller must keep alive: a
 * `SoundBuffer` is a shareable resource multiple `Sound`s can reference and play from at once, so
 * the `shared_ptr` keeps it alive for as long as any `Sound` still needs it, including past the
 * lifetime of whatever first constructed it.
 *
 * Internally builds an `ma_audio_buffer_ref` (an independent read cursor over the buffer's decoded
 * samples, shared with no copy) that its `ma_sound` reads through. Tearing this down is
 * order-sensitive -- see the destructor -- which is why `SoundSource`'s own destructor does
 * nothing and leaves it entirely to this class.
 */
class GL2D_AUDIO_API Sound : public SoundSource {
public:
	/**
	 * @brief Builds a sound ready to play the given buffer.
	 *
	 * @param engine The engine to play through; must outlive this sound.
	 * @param buffer The decoded audio data to play; kept alive by this sound for as long as
	 * needed.
	 */
	Sound(AudioEngine& engine, const std::shared_ptr<SoundBuffer>& buffer);

	/**
	 * @brief Stops playback and releases this sound's reference to its buffer.
	 */
	~Sound() override;

	Sound(const Sound&) = delete;
	Sound& operator=(const Sound&) = delete;

	/**
	 * @brief Takes over another sound, playback included.
	 *
	 * A sound that is playing keeps playing, uninterrupted: only pointers change hands, since the
	 * `ma_sound` and its buffer reference live on the heap. `other` is left invalid, and can be
	 * destroyed or given a new buffer with `setBuffer`.
	 *
	 * @param other The sound to take over.
	 */
	Sound(Sound&& other) noexcept;

	/**
	 * @brief Stops and releases this sound, then takes over another one, playback included.
	 *
	 * @param other The sound to take over; left invalid, as by the move constructor.
	 * @return This sound.
	 */
	Sound& operator=(Sound&& other) noexcept;

	/**
	 * @brief Replaces the buffer this sound plays, stopping any current playback.
	 *
	 * Volume, pitch, looping and spatialization settings are kept: they belong to the source, not
	 * to the buffer. The playing offset goes back to the beginning.
	 *
	 * @param newBuffer The buffer to play from now on.
	 */
	void setBuffer(const std::shared_ptr<SoundBuffer>& newBuffer);

	/**
	 * @brief Gets the buffer this sound plays.
	 *
	 * @return The buffer passed to the constructor or the last call to `setBuffer`.
	 */
	const std::shared_ptr<SoundBuffer>& getBuffer() const;

private:
	void rebuildFromBuffer();
	void releaseSound();

	std::shared_ptr<SoundBuffer> buffer;

	/** @brief An `ma_audio_buffer_ref*`. Opaque because `ma_audio_buffer_ref` is an anonymous-
	 * struct typedef in miniaudio.h, so unlike `ma_sound` it cannot be forward-declared -- do not
	 * "fix" this into a `struct ma_audio_buffer_ref*` forward declaration, it will not compile. */
	void* audioBufferRef = nullptr;
};

} /* namespace gl2d */

#endif /* SOUND_HPP_ */
