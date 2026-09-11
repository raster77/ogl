#include "gl2d/SoundBuffer.hpp"
#include "gl2d/StbVorbisDecodingBackend.hpp"

#include <miniaudio.h>

#include <iostream>

namespace gl2d {

namespace {

/*
 * Static storage duration on purpose. A ma_decoder_config only *borrows* this array -- miniaudio
 * copies the config struct, not what its pointers reach -- so it has to outlive every decoder built
 * from that config. A local array happens to work here, since each decode finishes inside the
 * function that declared it, but it is one refactor away from dangling; this is the same trap the
 * stb_vorbis bridge's onInit fell into with its drained stream buffer.
 */
const ma_decoding_backend_vtable* CUSTOM_BACKENDS[] = { &stbVorbisDecodingBackendVTable };

ma_decoder_config makeDecoderConfig() {
	/* 0 channels / 0 sample rate keeps the file's native values, matching miniaudio's own default
	 * and Texture2D's "use the file's own format" loading convention. */
	ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
	config.ppCustomBackendVTables = const_cast<ma_decoding_backend_vtable**>(CUSTOM_BACKENDS);
	config.customBackendCount = 1;
	config.pCustomBackendUserData = nullptr;
	return config;
}

} /* namespace */

SoundBuffer::SoundBuffer(const std::string& path) {
	ma_decoder_config config = makeDecoderConfig();

	void* pcmFrames = nullptr;
	ma_uint64 decodedFrameCount = 0;
	if (ma_decode_file(path.c_str(), &config, &decodedFrameCount, &pcmFrames) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to decode sound: " << path << std::endl;
		return;
	}

	/* ma_decode_* writes the format it actually decoded to back into the config it was given, which
	 * is how the native channel count and sample rate come back out of the 0/0 asked for above. */
	adoptDecodedFrames(pcmFrames, decodedFrameCount, config.channels, config.sampleRate);
}

SoundBuffer::SoundBuffer(const void* data, std::size_t sizeInBytes) {
	ma_decoder_config config = makeDecoderConfig();

	void* pcmFrames = nullptr;
	ma_uint64 decodedFrameCount = 0;
	if (ma_decode_memory(data, sizeInBytes, &config, &decodedFrameCount, &pcmFrames) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to decode sound from memory" << std::endl;
		return;
	}

	adoptDecodedFrames(pcmFrames, decodedFrameCount, config.channels, config.sampleRate);
}

SoundBuffer::~SoundBuffer() {
	/* ma_free, not delete[]: these frames were allocated by miniaudio's decoder and handed over to
	 * us -- see adoptDecodedFrames. Freeing a null pointer is valid, so no guard is needed. */
	ma_free(samples, nullptr);
}

void SoundBuffer::adoptDecodedFrames(void* decodedFrames, uint64_t decodedFrameCount,
		uint32_t decodedChannels, uint32_t decodedSampleRate) {
	/*
	 * Takes miniaudio's allocation over rather than copying it into an int16_t[] of our own. The
	 * decoded block *is* the whole file in PCM -- 14.6MB for a 40s 96kHz stereo file -- so copying
	 * it meant a second full pass over all of it, plus an allocation, for no gain; the `new
	 * int16_t[frameCount * channels]` that received it carried an unchecked 64-bit-to-size_t
	 * narrowing besides. Note it is the *work* that this saves, not the peak: measured, peak RSS
	 * barely moves, because it is dominated by the decoder growing its own output buffer by
	 * doubling, which already transiently holds more than the final size.
	 * ma_decode_* hands ownership to its caller and ma_free is how it is given back, hence the
	 * destructor above.
	 */
	samples = static_cast<int16_t*>(decodedFrames);
	frameCount = decodedFrameCount;
	channels = decodedChannels;
	sampleRate = decodedSampleRate;
	valid = true;
}

bool SoundBuffer::isValid() const {
	return valid;
}

uint32_t SoundBuffer::getChannelCount() const {
	return channels;
}

uint32_t SoundBuffer::getSampleRate() const {
	return sampleRate;
}

Time SoundBuffer::getDuration() const {
	if (!valid || sampleRate == 0) {
		return Time::Zero;
	}
	return Time::seconds(static_cast<float>(frameCount) / static_cast<float>(sampleRate));
}

} /* namespace gl2d */
