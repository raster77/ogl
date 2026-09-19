#include "gl2d/Music.hpp"
#include "gl2d/AudioEngine.hpp"
#include "Utf8Path.hpp"

#include <miniaudio.h>

#include <iostream>
#include <utility>

namespace gl2d {

Music::Music(AudioEngine& engine, const std::string& path) : SoundSource(engine) {
	constexpr ma_uint32 FLAGS = MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION;

	sound = new ma_sound();
#ifdef _WIN32
	/* The narrow variant would read the UTF-8 path in the ANSI code page -- see Utf8Path.hpp. The
	 * wide one opens through _wfopen and still lands on the vorbis bridge's generic onInit. */
	ma_result result = ma_sound_init_from_file_w(nativeEngine(), widenUtf8Path(path).c_str(), FLAGS, nullptr, nullptr, sound);
#else
	ma_result result = ma_sound_init_from_file(nativeEngine(), path.c_str(), FLAGS, nullptr, nullptr, sound);
#endif
	if (result != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to open music stream: " << path << std::endl;
		delete sound;
		sound = nullptr;
		return;
	}

	applySettings();
	valid = true;
}

Music::~Music() {
	releaseSound();
}

Music::Music(Music&& other) noexcept : SoundSource(std::move(other)) {
}

Music& Music::operator=(Music&& other) noexcept {
	if (this != &other) {
		releaseSound();
		SoundSource::operator=(std::move(other));
	}
	return *this;
}

void Music::releaseSound() {
	if (sound != nullptr) {
		ma_sound_uninit(sound);
		delete sound;
		sound = nullptr;
	}
	valid = false;
}

} /* namespace gl2d */
