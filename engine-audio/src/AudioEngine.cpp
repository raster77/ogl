#include "gl2d/AudioEngine.hpp"
#include "StbVorbisDecodingBackend.hpp"

#include <miniaudio.h>

#include <algorithm>
#include <iostream>

namespace gl2d {

namespace {

/* Static storage duration, for the reason spelled out in SoundBuffer.cpp: a config only borrows
 * this array. The resource manager happens to copy it (unlike ma_decoder_config, which does not),
 * so a local would survive here -- but the two installation points reading the same declaration is
 * worth more than the four bytes saved. */
const ma_decoding_backend_vtable* CUSTOM_BACKENDS[] = { &stbVorbisDecodingBackendVTable };

/* One enumerated playback device, under the name AudioEngine exposes for it. */
struct NamedDevice {
	std::string name;
	ma_device_id id;
	bool isDefault;
};

/* Enumerates context's playback devices, in backend order, under names made unique: a device whose
 * name an earlier one already took gets " (2)", " (3)"... appended -- two identical USB headsets
 * report the same name, and a name is the only handle the public API hands out. The suffix loops
 * past a name some real device already carries, so the result stays unique whatever the backend
 * reports. */
std::vector<NamedDevice> enumeratePlaybackDevices(ma_context* context) {
	std::vector<NamedDevice> devices;

	ma_device_info* playbackInfos = nullptr;
	ma_uint32 playbackCount = 0;
	if (ma_context_get_devices(context, &playbackInfos, &playbackCount, nullptr, nullptr) != MA_SUCCESS) {
		return devices;
	}

	auto isTaken = [&devices](const std::string& name) {
		return std::any_of(devices.begin(), devices.end(), [&name](const NamedDevice& device) {
			return device.name == name;
		});
	};

	devices.reserve(playbackCount);
	for (ma_uint32 i = 0; i < playbackCount; ++i) {
		const std::string rawName(playbackInfos[i].name);
		std::string name = rawName;
		for (int occurrence = 2; isTaken(name); ++occurrence) {
			name = rawName + " (" + std::to_string(occurrence) + ")";
		}
		devices.push_back(NamedDevice { name, playbackInfos[i].id, playbackInfos[i].isDefault != MA_FALSE });
	}
	return devices;
}

} /* namespace */

AudioEngine::AudioEngine(const std::string& deviceName) {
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

	/* The engine's device is opened on this same context rather than on one ma_engine_init would
	 * create for itself: a device ID only means something to the backend that enumerated it, and two
	 * separately initialized contexts are not guaranteed to settle on the same backend (PulseAudio
	 * unreachable for one, reachable for the other). Passing it in also makes it ours to uninit --
	 * a device only tears down a context it created itself. */
	ma_context_config contextConfig = ma_context_config_init();
	contextConfig.pLog = ma_resource_manager_get_log(resourceManager);
	context = new ma_context();
	if (ma_context_init(nullptr, 0, &contextConfig, context) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to initialize the audio backend" << std::endl;
		delete context;
		context = nullptr;
		shutdown();
		return;
	}

	ma_engine_config engineConfig = ma_engine_config_init();
	engineConfig.pResourceManager = resourceManager;
	engineConfig.pContext = context;

	/* Kept alive for the duration of ma_engine_init below: engineConfig.pPlaybackDeviceID only
	 * needs to point at a valid ma_device_id while that call runs, since it copies the value into
	 * the device it creates rather than retaining the pointer. */
	ma_device_id deviceId;
	if (!deviceName.empty()) {
		std::vector<NamedDevice> devices = enumeratePlaybackDevices(context);
		auto found = std::find_if(devices.begin(), devices.end(), [&deviceName](const NamedDevice& device) {
			return device.name == deviceName;
		});
		if (found != devices.end()) {
			deviceId = found->id;
			engineConfig.pPlaybackDeviceID = &deviceId;
		} else {
			std::cerr << "[gl2d] playback device not found, falling back to the default: " << deviceName << std::endl;
		}
	}

	engine = new ma_engine();
	ma_result result = ma_engine_init(&engineConfig, engine);
	if (result != MA_SUCCESS && engineConfig.pPlaybackDeviceID != nullptr) {
		/* The device exists but would not open -- busy, held exclusively, or unplugged since it was
		 * enumerated. The default device may still work, which is the fallback the constructor
		 * promises for any device it cannot use. */
		std::cerr << "[gl2d] failed to open playback device, falling back to the default: " << deviceName << std::endl;
		engineConfig.pPlaybackDeviceID = nullptr;
		result = ma_engine_init(&engineConfig, engine);
	}
	if (result != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to initialize the audio playback device" << std::endl;
		delete engine;
		engine = nullptr;
		shutdown();
		return;
	}

	valid = true;
}

AudioEngine::~AudioEngine() {
	shutdown();
}

void AudioEngine::shutdown() {
	/* Engine first: its device runs on context and its sounds decode through resourceManager. Then
	 * context before resourceManager, since the context logs through resourceManager's ma_log
	 * (contextConfig.pLog in the constructor). */
	if (engine != nullptr) {
		ma_engine_uninit(engine);
		delete engine;
		engine = nullptr;
	}
	if (context != nullptr) {
		ma_context_uninit(context);
		delete context;
		context = nullptr;
	}
	if (resourceManager != nullptr) {
		ma_resource_manager_uninit(resourceManager);
		delete resourceManager;
		resourceManager = nullptr;
	}
	valid = false;
}

std::vector<std::string> AudioEngine::getAvailableDevices() {
	std::vector<std::string> names;

	/* A throwaway context: this is static, so there is no engine's context to borrow. The names
	 * still resolve correctly in a constructor, which enumerates again on its own context. */
	ma_context context;
	if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
		return names;
	}
	for (NamedDevice& device : enumeratePlaybackDevices(&context)) {
		names.push_back(std::move(device.name));
	}
	ma_context_uninit(&context);
	return names;
}

bool AudioEngine::isValid() const {
	return valid;
}

std::string AudioEngine::getDevice() const {
	ma_device* device = ma_engine_get_device(engine);
	if (device == nullptr) {
		return std::string();
	}

	/* Answered from the enumeration rather than device->playback.name, so the result is the same
	 * (possibly suffixed) name getAvailableDevices() lists, and round-trips through the constructor.
	 * A device opened by ID is matched by that ID; the default device was opened without one
	 * (playback.pID is null), so it is matched through the backend's isDefault flag instead -- which
	 * also recovers its real name on a backend that reports it as "Default Playback Device". */
	std::vector<NamedDevice> devices = enumeratePlaybackDevices(device->pContext);
	for (const NamedDevice& candidate : devices) {
		if (device->playback.pID != nullptr ? ma_device_id_equal(&candidate.id, device->playback.pID) != MA_FALSE
				: candidate.isDefault) {
			return candidate.name;
		}
	}

	/* No match: a backend that flags no device as the default. device->playback.name is only worth
	 * returning if it is also a name the list carries -- otherwise it can be a placeholder such as
	 * "Default Playback Device", which the constructor would not recognise, breaking the promise
	 * that this name round-trips. */
	const std::string reportedName(device->playback.name);
	const bool listed = std::any_of(devices.begin(), devices.end(), [&reportedName](const NamedDevice& candidate) {
		return candidate.name == reportedName;
	});
	return listed ? reportedName : std::string();
}

void AudioEngine::setVolume(float volume) {
	ma_engine_set_volume(engine, volume);
}

float AudioEngine::getVolume() const {
	return ma_engine_get_volume(engine);
}

void AudioEngine::setListenerPosition(float x, float y, float z) {
	ma_engine_listener_set_position(engine, 0, x, y, z);
}

std::array<float, 3> AudioEngine::getListenerPosition() const {
	ma_vec3f position = ma_engine_listener_get_position(engine, 0);
	return { position.x, position.y, position.z };
}

ma_engine* AudioEngine::nativeEngine() const {
	return engine;
}

} /* namespace gl2d */
