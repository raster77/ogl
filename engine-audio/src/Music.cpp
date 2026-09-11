#include "gl2d/Music.hpp"
#include "gl2d/AudioEngine.hpp"

#include <miniaudio.h>

#include <iostream>

namespace gl2d {

Music::Music(AudioEngine& engine, const std::string& path) : SoundSource(engine) {
	sound = new ma_sound();
	if (ma_sound_init_from_file(nativeEngine(), path.c_str(),
			MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr, sound) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to open music stream: " << path << std::endl;
		delete sound;
		sound = nullptr;
		return;
	}

	valid = true;
}

Music::~Music() {
	if (sound != nullptr) {
		ma_sound_uninit(sound);
		delete sound;
	}
}

} /* namespace gl2d */
