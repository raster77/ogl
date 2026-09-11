#ifndef MUSIC_HPP_
#define MUSIC_HPP_

#include "gl2d/SoundSource.hpp"

#include <string>

namespace gl2d {

class AudioEngine;

/**
 * @brief Streams an audio file directly from disk, in the style of SFML's `sf::Music`.
 *
 * Unlike `Sound`/`SoundBuffer`, the file is never fully decoded into memory -- suited to long
 * background tracks, where `SoundBuffer`'s up-front full decode would be wasteful. Streaming goes
 * through `AudioEngine`'s resource manager, which is what makes the stb_vorbis decoding backend
 * (registered there) apply here too, so `.ogg` streams exactly like miniaudio's built-in formats.
 */
class Music : public SoundSource {
public:
	/**
	 * @brief Opens an audio file (`.wav`, `.flac`, `.mp3` or `.ogg`) for streaming playback.
	 *
	 * Errors are logged to `std::cerr` and leave this music invalid; callers are expected to check
	 * `isValid` before playing it.
	 *
	 * @param engine The engine to play through; must outlive this music.
	 * @param path Path to the audio file.
	 */
	Music(AudioEngine& engine, const std::string& path);

	/**
	 * @brief Stops playback and closes the stream.
	 */
	~Music() override;

	Music(const Music&) = delete;
	Music& operator=(const Music&) = delete;
};

} /* namespace gl2d */

#endif /* MUSIC_HPP_ */
