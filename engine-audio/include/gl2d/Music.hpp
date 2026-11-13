#ifndef MUSIC_HPP_
#define MUSIC_HPP_

#include "gl2d/AudioApiExport.hpp"

#include "gl2d/SoundSource.hpp"

#include <string>

namespace gl2d {

class AudioEngine;

/**
 * @brief Streams an audio file.
 *
 * Unlike `Sound`/`SoundBuffer`, the file is never fully decoded into memory -- suited to long
 * background tracks, where `SoundBuffer`'s up-front full decode would be wasteful: PCM is decoded
 * as it plays. Streaming goes through `AudioEngine`'s resource manager, which is what makes the
 * stb_vorbis decoding backend (registered there) apply here too.
 *
 * One difference for `.ogg`: the stb_vorbis bridge can only decode from a complete buffer, so an
 * `.ogg` file's *compressed* bytes are read into memory in full when the music is opened, on the
 * calling thread, and held for its lifetime -- typically a tenth of the decoded size, but not
 * nothing for a very long track. `.wav`, `.flac` and `.mp3` are read from disk as they play. See
 * `StbVorbisDecodingBackend.hpp` for why.
 */
class GL2D_AUDIO_API Music : public SoundSource {
public:
	/**
	 * @brief Opens an audio file (`.wav`, `.flac`, `.mp3` or `.ogg`) for streaming playback.
	 *
	 * Errors are logged to `std::cerr` and leave this music invalid; callers are expected to check
	 * `isValid` before playing it.
	 *
	 * @param engine The engine to play through; must outlive this music.
	 * @param path Path to the audio file, UTF-8 encoded (also on Windows).
	 */
	Music(AudioEngine& engine, const std::string& path);

	/**
	 * @brief Stops playback and closes the stream.
	 */
	~Music() override;

	Music(const Music&) = delete;
	Music& operator=(const Music&) = delete;

	/**
	 * @brief Takes over another music, playback included.
	 *
	 * A stream that is playing keeps playing, uninterrupted: the `ma_sound` lives on the heap, so
	 * only a pointer changes hands. `other` is left invalid, and can only be destroyed.
	 *
	 * @param other The music to take over.
	 */
	Music(Music&& other) noexcept;

	/**
	 * @brief Stops and closes this music's stream, then takes over another one, playback included.
	 *
	 * @param other The music to take over; left invalid, as by the move constructor.
	 * @return This music.
	 */
	Music& operator=(Music&& other) noexcept;

private:
	/** @brief Stops and closes the stream, leaving this music invalid. */
	void releaseSound();
};

} /* namespace gl2d */

#endif /* MUSIC_HPP_ */
