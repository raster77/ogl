#include "gl2d/SoundSource.hpp"
#include "gl2d/AudioEngine.hpp"

#include <miniaudio.h>

#include <utility>

namespace gl2d {

SoundSource::SoundSource(AudioEngine& engine) : engine(&engine) {
}

SoundSource::SoundSource(SoundSource&& other) noexcept :
		engine(other.engine), sound(std::exchange(other.sound, nullptr)), valid(std::exchange(other.valid, false)),
		volume(other.volume), pitch(other.pitch), looping(other.looping),
		spatializationEnabled(other.spatializationEnabled), positionX(other.positionX), positionY(other.positionY),
		positionZ(other.positionZ), relativeToListener(other.relativeToListener), minDistance(other.minDistance),
		maxDistance(other.maxDistance), attenuation(other.attenuation) {
}

SoundSource& SoundSource::operator=(SoundSource&& other) noexcept {
	engine = other.engine;
	sound = std::exchange(other.sound, nullptr);
	valid = std::exchange(other.valid, false);
	volume = other.volume;
	pitch = other.pitch;
	looping = other.looping;
	spatializationEnabled = other.spatializationEnabled;
	positionX = other.positionX;
	positionY = other.positionY;
	positionZ = other.positionZ;
	relativeToListener = other.relativeToListener;
	minDistance = other.minDistance;
	maxDistance = other.maxDistance;
	attenuation = other.attenuation;
	return *this;
}

ma_engine* SoundSource::nativeEngine() const {
	return engine->nativeEngine();
}

void SoundSource::applySettings() {
	ma_sound_set_volume(sound, volume);
	ma_sound_set_pitch(sound, pitch);
	ma_sound_set_looping(sound, looping ? MA_TRUE : MA_FALSE);
	ma_sound_set_spatialization_enabled(sound, spatializationEnabled ? MA_TRUE : MA_FALSE);
	ma_sound_set_position(sound, positionX, positionY, positionZ);
	ma_sound_set_positioning(sound, relativeToListener ? ma_positioning_relative : ma_positioning_absolute);
	ma_sound_set_min_distance(sound, minDistance);
	ma_sound_set_max_distance(sound, maxDistance);
	ma_sound_set_rolloff(sound, attenuation);
}

bool SoundSource::isValid() const {
	return valid;
}

void SoundSource::play() {
	ma_sound_start(sound);
}

void SoundSource::pause() {
	ma_sound_stop(sound);
}

void SoundSource::stop() {
	ma_sound_stop(sound);
	ma_sound_seek_to_pcm_frame(sound, 0);
}

SoundSource::Status SoundSource::getStatus() const {
	if (ma_sound_is_playing(sound)) {
		return Status::Playing;
	}

	/*
	 * A sound that ran to its end has to be tested for before the cursor is: miniaudio stops the
	 * sound itself at that point but leaves the cursor sitting at the end, so going by the cursor
	 * alone would report Paused for a sound that finished on its own -- and a later play() restarts
	 * it from the beginning (ma_sound_start seeks back when at-end), which is precisely the
	 * distinction between the two states. See tests/SoundStatusAtEnd.cpp.
	 */
	if (ma_sound_at_end(sound)) {
		return Status::Stopped;
	}

	ma_uint64 cursor = 0;
	ma_sound_get_cursor_in_pcm_frames(sound, &cursor);
	return cursor == 0 ? Status::Stopped : Status::Paused;
}

void SoundSource::setLooping(bool looping) {
	this->looping = looping;
	ma_sound_set_looping(sound, looping ? MA_TRUE : MA_FALSE);
}

bool SoundSource::isLooping() const {
	return looping;
}

void SoundSource::setVolume(float volume) {
	this->volume = volume;
	ma_sound_set_volume(sound, volume);
}

float SoundSource::getVolume() const {
	return volume;
}

void SoundSource::setPitch(float pitch) {
	this->pitch = pitch;
	ma_sound_set_pitch(sound, pitch);
}

float SoundSource::getPitch() const {
	return pitch;
}

void SoundSource::setSpatializationEnabled(bool enabled) {
	spatializationEnabled = enabled;
	ma_sound_set_spatialization_enabled(sound, enabled ? MA_TRUE : MA_FALSE);
}

bool SoundSource::isSpatializationEnabled() const {
	return spatializationEnabled;
}

void SoundSource::setPosition(float x, float y, float z) {
	positionX = x;
	positionY = y;
	positionZ = z;
	ma_sound_set_position(sound, x, y, z);
}

std::array<float, 3> SoundSource::getPosition() const {
	return { positionX, positionY, positionZ };
}

void SoundSource::setRelativeToListener(bool relative) {
	relativeToListener = relative;
	ma_sound_set_positioning(sound, relative ? ma_positioning_relative : ma_positioning_absolute);
}

bool SoundSource::isRelativeToListener() const {
	return relativeToListener;
}

void SoundSource::setMinDistance(float distance) {
	minDistance = distance;
	ma_sound_set_min_distance(sound, distance);
}

float SoundSource::getMinDistance() const {
	return minDistance;
}

void SoundSource::setMaxDistance(float distance) {
	maxDistance = distance;
	ma_sound_set_max_distance(sound, distance);
}

float SoundSource::getMaxDistance() const {
	return maxDistance;
}

void SoundSource::setAttenuation(float attenuation) {
	this->attenuation = attenuation;
	ma_sound_set_rolloff(sound, attenuation);
}

float SoundSource::getAttenuation() const {
	return attenuation;
}

Time SoundSource::getDuration() const {
	float seconds = 0.0f;
	if (ma_sound_get_length_in_seconds(sound, &seconds) != MA_SUCCESS) {
		return Time::Zero;
	}
	return Time::seconds(seconds);
}

Time SoundSource::getPlayingOffset() const {
	float seconds = 0.0f;
	if (ma_sound_get_cursor_in_seconds(sound, &seconds) != MA_SUCCESS) {
		return Time::Zero;
	}
	return Time::seconds(seconds);
}

void SoundSource::setPlayingOffset(Time offset) {
	/*
	 * ma_sound_seek_to_second, not a hand-rolled seconds-to-frames conversion: a seek addresses the
	 * *data source*, whose frames are in the file's own sample rate, while the engine's sample rate
	 * is the playback device's. Converting with the latter lands off by the ratio between the two
	 * whenever a file isn't already at the device rate -- 0.5s into a 44.1kHz file on a 48kHz device
	 * seeks to 0.544s. See tests/SoundSeekSampleRate.cpp.
	 */
	ma_sound_seek_to_second(sound, offset.asSeconds());
}

} /* namespace gl2d */
