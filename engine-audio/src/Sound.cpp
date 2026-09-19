#include "gl2d/Sound.hpp"
#include "gl2d/AudioEngine.hpp"
#include "gl2d/SoundBuffer.hpp"

#include <miniaudio.h>

#include <iostream>
#include <utility>

namespace gl2d {

Sound::Sound(AudioEngine& engine, const std::shared_ptr<SoundBuffer>& buffer) :
		SoundSource(engine), buffer(buffer) {
	rebuildFromBuffer();
}

Sound::~Sound() {
	releaseSound();
}

Sound::Sound(Sound&& other) noexcept :
		SoundSource(std::move(other)), buffer(std::move(other.buffer)),
		audioBufferRef(std::exchange(other.audioBufferRef, nullptr)) {
}

Sound& Sound::operator=(Sound&& other) noexcept {
	if (this != &other) {
		releaseSound();
		SoundSource::operator=(std::move(other));
		buffer = std::move(other.buffer);
		audioBufferRef = std::exchange(other.audioBufferRef, nullptr);
	}
	return *this;
}

void Sound::setBuffer(const std::shared_ptr<SoundBuffer>& newBuffer) {
	releaseSound();
	buffer = newBuffer;
	rebuildFromBuffer();
}

const std::shared_ptr<SoundBuffer>& Sound::getBuffer() const {
	return buffer;
}

void Sound::rebuildFromBuffer() {
	/* Reached from the constructor and from setBuffer alike, so the message names neither. */
	if (!buffer || !buffer->isValid()) {
		std::cerr << "[gl2d] Sound given an invalid or missing SoundBuffer" << std::endl;
		return;
	}

	auto* ref = new ma_audio_buffer_ref();
	if (ma_audio_buffer_ref_init(ma_format_s16, buffer->channels, buffer->samples, buffer->frameCount, ref) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to reference the sound buffer's decoded samples" << std::endl;
		delete ref;
		return;
	}
	/*
	 * ma_audio_buffer_ref_init takes no sample rate parameter in this miniaudio version -- its own
	 * source marks the field "TODO: Version 0.12. Set this to sampleRate", leaving it 0 -- which
	 * breaks every seconds-based ma_sound_* call (get_cursor_in_seconds, get_length_in_seconds,
	 * dividing by a reported sample rate of 0). sampleRate is a plain public field of
	 * ma_audio_buffer_ref though, and ma_audio_buffer_ref__data_source_on_get_data_format reads it
	 * directly, so setting it here after init is a correct, minimal workaround for this version.
	 */
	ref->sampleRate = buffer->sampleRate;
	audioBufferRef = ref;

	sound = new ma_sound();
	if (ma_sound_init_from_data_source(nativeEngine(), reinterpret_cast<ma_data_source*>(ref),
			MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, sound) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to initialize sound playback" << std::endl;
		delete sound;
		sound = nullptr;
		ma_audio_buffer_ref_uninit(ref);
		delete ref;
		audioBufferRef = nullptr;
		return;
	}

	applySettings();
	valid = true;
}

void Sound::releaseSound() {
	if (sound != nullptr) {
		/* The live ma_sound holds a pointer to the buffer ref as its data source and may still
		 * touch it while detaching from the mix graph, so it must be torn down first. */
		ma_sound_uninit(sound);
		delete sound;
		sound = nullptr;
	}
	if (audioBufferRef != nullptr) {
		auto* ref = static_cast<ma_audio_buffer_ref*>(audioBufferRef);
		ma_audio_buffer_ref_uninit(ref);
		delete ref;
		audioBufferRef = nullptr;
	}
	valid = false;
}

} /* namespace gl2d */
