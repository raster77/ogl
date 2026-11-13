#ifndef AUDIOENGINE_HPP_
#define AUDIOENGINE_HPP_

#include "gl2d/AudioApiExport.hpp"

#include <array>
#include <string>
#include <vector>

struct ma_engine;
struct ma_context;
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
class GL2D_AUDIO_API AudioEngine {
public:
	/**
	 * @brief Opens a playback device and its decoding resources.
	 *
	 * @param deviceName Name of the playback device to open, as returned by
	 * `getAvailableDevices()`. Empty (the default) opens the system's default playback device.
	 *
	 * A device that cannot be used -- a name that matches no currently available device, or a device
	 * that is found but fails to open (busy, held exclusively, unplugged since it was listed) -- falls
	 * back to the default device rather than failing outright, and is logged to `std::cerr`. Only
	 * when the default device cannot be opened either is the engine left invalid. Callers are
	 * expected to check `isValid` before constructing any `Sound`/`Music` against it.
	 */
	explicit AudioEngine(const std::string& deviceName = std::string());

	/**
	 * @brief Shuts down the engine and its decoding resources.
	 */
	~AudioEngine();

	AudioEngine(const AudioEngine&) = delete;
	AudioEngine& operator=(const AudioEngine&) = delete;

	/**
	 * @brief Lists the names of the playback devices currently available on the system.
	 *
	 * Safe to call before constructing any `AudioEngine` -- enumeration needs no playback device of
	 * its own, only miniaudio's device backend. Pass one of the returned names to the constructor to
	 * open that device.
	 *
	 * Names are unique: a device whose name an earlier one already carries (two identical headsets,
	 * say) is listed with ` (2)`, ` (3)`... appended, so every entry opens the device it stands for.
	 *
	 * @return The available playback device names, in the order the backend reports them; empty if
	 * none could be enumerated.
	 */
	static std::vector<std::string> getAvailableDevices();

	/**
	 * @brief Tells whether the playback device and decoding resources initialized successfully.
	 *
	 * @return `true` if this engine can be used to construct `Sound`/`Music`, `false` otherwise.
	 */
	bool isValid() const;

	/**
	 * @brief Gets the name of the playback device this engine is currently using.
	 *
	 * Enumerates the system's devices on every call, which takes milliseconds on WASAPI or
	 * PulseAudio: ask once and keep the answer, never per frame.
	 *
	 * @return The active playback device's name, spelled as `getAvailableDevices()` lists it, or an
	 * empty string if the engine is invalid or its device cannot be found in that list (the default
	 * device, on a backend that flags none of its devices as the default).
	 */
	std::string getDevice() const;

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

	/**
	 * @brief Sets the position of the listener spatialized sources are panned and attenuated
	 * around.
	 *
	 * gl2d exposes a single listener, always miniaudio's listener index 0 -- one global listener,
	 * matching SFML's `sf::Listener` -- so this is the counterpart to `SoundSource::setPosition` on
	 * every `Sound`/`Music` that has `setSpatializationEnabled(true)`. Typically set once per frame
	 * to the camera's or the player's world position; a source that never enables spatialization is
	 * unaffected by it.
	 *
	 * @param x World X coordinate.
	 * @param y World Y coordinate.
	 * @param z World Z coordinate; `0` (the default) is enough for a purely 2D game, where only the
	 * X/Y difference between a source and the listener should matter.
	 */
	void setListenerPosition(float x, float y, float z = 0.0f);

	/**
	 * @brief Gets the listener position set with `setListenerPosition`.
	 *
	 * @return The position as `{x, y, z}`, `{0, 0, 0}` by default.
	 */
	std::array<float, 3> getListenerPosition() const;

private:
	friend class SoundSource;

	/** @brief Native handle `SoundSource`'s derived classes build their `ma_sound` from. */
	ma_engine* nativeEngine() const;

	/** @brief Releases whatever the constructor managed to initialize, in dependency order. */
	void shutdown();

	ma_engine* engine = nullptr;
	ma_context* context = nullptr;
	ma_resource_manager* resourceManager = nullptr;
	bool valid = false;
};

} /* namespace gl2d */

#endif /* AUDIOENGINE_HPP_ */
