#ifndef AUDIOENGINE_HPP_
#define AUDIOENGINE_HPP_

struct ma_engine;
struct ma_resource_manager;

namespace gl2d {

/**
 * @brief Owns the audio playback device and decoding resources every `Sound`/`Music` plays
 * through.
 *
 * Wraps miniaudio's `ma_engine`, backed by a `ma_resource_manager` this class builds itself so it
 * can install the stb_vorbis decoding backend (see `StbVorbisDecodingBackend`) into it -- this is
 * what makes `.ogg` files, not just miniaudio's built-in WAV/FLAC/MP3, loadable by both `Music`
 * (streamed) and `SoundBuffer` (fully decoded).
 *
 * Unlike `RenderWindow`'s ref-counted GLFW init/shutdown across instances, this class needs no
 * such bookkeeping: `ma_engine_init`/`ma_engine_uninit` are fully self-contained per instance, with
 * no shared global audio-subsystem handle the way GLFW has one process-wide window-system
 * connection. Plain RAII is enough.
 */
class AudioEngine {
public:
	/**
	 * @brief Opens the default playback device and its decoding resources.
	 *
	 * Device/backend errors are logged to `std::cerr` and leave the engine invalid; callers are
	 * expected to check `isValid` before constructing any `Sound`/`Music` against it.
	 */
	AudioEngine();

	/**
	 * @brief Shuts down the engine and its decoding resources.
	 */
	~AudioEngine();

	AudioEngine(const AudioEngine&) = delete;
	AudioEngine& operator=(const AudioEngine&) = delete;

	/**
	 * @brief Tells whether the playback device and decoding resources initialized successfully.
	 *
	 * @return `true` if this engine can be used to construct `Sound`/`Music`, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Sets the master volume applied to every sound played through this engine.
	 *
	 * @param volume Linear amplitude multiplier; `1.0` is unity gain, `0.0` is silence.
	 */
	void setVolume(float volume);

	/**
	 * @brief Gets the master volume set with `setVolume`.
	 *
	 * @return The linear amplitude multiplier, `1.0` by default.
	 */
	float getVolume() const;

private:
	friend class SoundSource;

	/** @brief Native handle `SoundSource`'s derived classes build their `ma_sound` from. */
	ma_engine* nativeEngine() const;

	ma_engine* engine = nullptr;
	ma_resource_manager* resourceManager = nullptr;
	bool valid = false;
};

} /* namespace gl2d */

#endif /* AUDIOENGINE_HPP_ */
