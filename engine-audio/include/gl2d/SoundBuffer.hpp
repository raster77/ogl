#ifndef SOUNDBUFFER_HPP_
#define SOUNDBUFFER_HPP_

#include "gl2d/AudioApiExport.hpp"

#include "gl2d/Time.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace gl2d {

/**
 * @brief Fully-decoded, shareable audio data.
 *
 * Meant for short sound effects: the whole file is decoded into memory up front (via miniaudio's
 * one-shot decoder, with the stb_vorbis backend installed so `.ogg` decodes the same as
 * miniaudio's built-in WAV/FLAC/MP3), so multiple `Sound`s can play it back-to-back or overlapping
 * with no repeated decode cost. For long tracks, use `Music` instead, which streams from disk
 * rather than holding the whole decoded file in memory.
 *
 * Independent of `AudioEngine`: decoding needs no playback device, the same way `Texture2D` needs
 * only a current GL context and not any other engine object -- a `SoundBuffer` can be constructed
 * before any `AudioEngine` exists.
 *
 * A `SoundBuffer` is meant to be held by every `Sound` playing it via `std::shared_ptr`, exactly
 * like `Sprite` holds its `Texture2D` -- see `Sound`'s constructor.
 */
class GL2D_AUDIO_API SoundBuffer {
public:
	/**
	 * @brief Decodes an audio file (`.wav`, `.flac`, `.mp3` or `.ogg`) fully into memory.
	 *
	 * Decode errors are logged to `std::cerr` and leave the buffer invalid; callers are expected
	 * to check `isValid` before constructing a `Sound` from it.
	 *
	 * @param path Path to the audio file, UTF-8 encoded (also on Windows).
	 */
	explicit SoundBuffer(const std::string& path);

	/**
	 * @brief Decodes an audio file already loaded into memory.
	 *
	 * Decode errors are logged to `std::cerr` and leave the buffer invalid; callers are expected
	 * to check `isValid` before constructing a `Sound` from it.
	 *
	 * @param data Pointer to the encoded file's bytes.
	 * @param sizeInBytes Size of the buffer pointed to by `data`, in bytes.
	 */
	SoundBuffer(const void* data, std::size_t sizeInBytes);

	/**
	 * @brief Frees the decoded audio data.
	 */
	~SoundBuffer();

	SoundBuffer(const SoundBuffer&) = delete;
	SoundBuffer& operator=(const SoundBuffer&) = delete;

	/**
	 * @brief Tells whether the file decoded successfully.
	 *
	 * @return `true` if this buffer can be used to construct a `Sound`, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Gets the decoded channel count.
	 *
	 * @return The channel count, or `0` if invalid.
	 */
	uint32_t getChannelCount() const;

	/**
	 * @brief Gets the decoded sample rate.
	 *
	 * @return The sample rate in Hz, or `0` if invalid.
	 */
	uint32_t getSampleRate() const;

	/**
	 * @brief Gets the total playback duration of the decoded data.
	 *
	 * @return The duration, or `Time::Zero` if invalid.
	 */
	Time getDuration() const;

private:
	friend class Sound;

	/**
	 * @brief Takes ownership of a freshly decoded block and marks this buffer valid.
	 *
	 * @param decodedFrames The decoded interleaved s16 frames, as returned by miniaudio's decoder;
	 * this buffer frees them.
	 * @param decodedFrameCount Number of frames in `decodedFrames`.
	 * @param decodedChannels Channel count the file decoded to.
	 * @param decodedSampleRate Sample rate the file decoded to, in Hz.
	 */
	void adoptDecodedFrames(void* decodedFrames, uint64_t decodedFrameCount, uint32_t decodedChannels,
			uint32_t decodedSampleRate);

	int16_t* samples = nullptr;
	uint64_t frameCount = 0;
	uint32_t channels = 0;
	uint32_t sampleRate = 0;
	bool valid = false;
};

} /* namespace gl2d */

#endif /* SOUNDBUFFER_HPP_ */
