#include "gl2d/SoundSource.hpp"
#include "gl2d/AudioEngine.hpp"

#include <miniaudio.h>

namespace gl2d {

SoundSource::SoundSource(AudioEngine& engine) : engine(&engine) {
}

ma_engine* SoundSource::nativeEngine() const {
	return engine->nativeEngine();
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
	ma_sound_set_looping(sound, looping ? MA_TRUE : MA_FALSE);
}

bool SoundSource::isLooping() const {
	return ma_sound_is_looping(sound) == MA_TRUE;
}

void SoundSource::setVolume(float volume) {
	ma_sound_set_volume(sound, volume);
}

float SoundSource::getVolume() const {
	return ma_sound_get_volume(sound);
}

void SoundSource::setPitch(float pitch) {
	ma_sound_set_pitch(sound, pitch);
}

float SoundSource::getPitch() const {
	return ma_sound_get_pitch(sound);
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
