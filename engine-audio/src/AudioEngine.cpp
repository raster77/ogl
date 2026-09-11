#include "gl2d/AudioEngine.hpp"
#include "gl2d/StbVorbisDecodingBackend.hpp"

#include <miniaudio.h>

#include <iostream>

namespace gl2d {

namespace {

/* Static storage duration, for the reason spelled out in SoundBuffer.cpp: a config only borrows
 * this array. The resource manager happens to copy it (unlike ma_decoder_config, which does not),
 * so a local would survive here -- but the two installation points reading the same declaration is
 * worth more than the four bytes saved. */
const ma_decoding_backend_vtable* CUSTOM_BACKENDS[] = { &stbVorbisDecodingBackendVTable };

} /* namespace */

AudioEngine::AudioEngine() {
	ma_resource_manager_config resourceManagerConfig = ma_resource_manager_config_init();
	resourceManagerConfig.ppCustomDecodingBackendVTables = const_cast<ma_decoding_backend_vtable**>(CUSTOM_BACKENDS);
	resourceManagerConfig.customDecodingBackendCount = 1;
	resourceManagerConfig.pCustomDecodingBackendUserData = nullptr;

	resourceManager = new ma_resource_manager();
	if (ma_resource_manager_init(&resourceManagerConfig, resourceManager) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to initialize the audio resource manager" << std::endl;
		delete resourceManager;
		resourceManager = nullptr;
		return;
	}

	ma_engine_config engineConfig = ma_engine_config_init();
	engineConfig.pResourceManager = resourceManager;

	engine = new ma_engine();
	if (ma_engine_init(&engineConfig, engine) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to initialize the audio playback device" << std::endl;
		delete engine;
		engine = nullptr;
		ma_resource_manager_uninit(resourceManager);
		delete resourceManager;
		resourceManager = nullptr;
		return;
	}

	valid = true;
}

AudioEngine::~AudioEngine() {
	if (engine != nullptr) {
		ma_engine_uninit(engine);
		delete engine;
	}
	if (resourceManager != nullptr) {
		ma_resource_manager_uninit(resourceManager);
		delete resourceManager;
	}
}

bool AudioEngine::isValid() const {
	return valid;
}

void AudioEngine::setVolume(float volume) {
	ma_engine_set_volume(engine, volume);
}

float AudioEngine::getVolume() const {
	return ma_engine_get_volume(engine);
}

ma_engine* AudioEngine::nativeEngine() const {
	return engine;
}

} /* namespace gl2d */
