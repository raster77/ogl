#include "gl2d/SoundBuffer.hpp"
#include "StbVorbisDecodingBackend.hpp"
#include "Utf8Path.hpp"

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

/*
 * Reads a decoder to its end into one ma_realloc'ed block, then uninits it -- what ma_decode_file
 * does internally (ma_decoder__full_decode_and_uninit), which is static in miniaudio.h and so cannot
 * be called on a decoder we opened ourselves. Same growth policy (doubling from 4096 frames), same
 * allocator, so the block is still one for ma_free. Returns null, having freed everything, on
 * failure.
 */
void* decodeAllAndUninit(ma_decoder& decoder, ma_uint64& frameCountOut) {
	const ma_uint64 bytesPerFrame = ma_get_bytes_per_frame(decoder.outputFormat, decoder.outputChannels);
	void* frames = nullptr;
	ma_uint64 capacity = 0;
	ma_uint64 total = 0;
	for (;;) {
		if (total == capacity) {
			const ma_uint64 newCapacity = capacity == 0 ? 4096 : capacity * 2;
			if (newCapacity * bytesPerFrame > MA_SIZE_MAX) {
				ma_free(frames, nullptr);
				ma_decoder_uninit(&decoder);
				return nullptr;
			}
			void* grown = ma_realloc(frames, static_cast<size_t>(newCapacity * bytesPerFrame), nullptr);
			if (grown == nullptr) {
				ma_free(frames, nullptr);
				ma_decoder_uninit(&decoder);
				return nullptr;
			}
			frames = grown;
			capacity = newCapacity;
		}

		const ma_uint64 toRead = capacity - total;
		ma_uint64 framesRead = 0;
		ma_result result = ma_decoder_read_pcm_frames(&decoder, static_cast<ma_uint8*>(frames) + total * bytesPerFrame,
				toRead, &framesRead);
		total += framesRead;
		if (result != MA_SUCCESS || framesRead < toRead) {
			break;
		}
	}

	ma_decoder_uninit(&decoder);
	frameCountOut = total;
	return frames;
}

} /* namespace */

SoundBuffer::SoundBuffer(const std::string& path) {
	ma_decoder_config config = makeDecoderConfig();

	/*
	 * Not ma_decode_file: it only takes a narrow path, which on Windows reaches fopen and is read in
	 * the ANSI code page rather than as UTF-8 -- any accented or CJK character in the path and the
	 * file does not open (see Utf8Path.hpp). Opening the decoder ourselves lets Windows go through
	 * the wide variant. Both variants take the same route ma_decode_file did (the VFS, hence the
	 * vorbis bridge's generic onInit), and decodeAllAndUninit does the rest of what it did.
	 */
	ma_decoder decoder;
#ifdef _WIN32
	ma_result result = ma_decoder_init_vfs_w(nullptr, widenUtf8Path(path).c_str(), &config, &decoder);
#else
	ma_result result = ma_decoder_init_vfs(nullptr, path.c_str(), &config, &decoder);
#endif
	if (result != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to decode sound: " << path << std::endl;
		return;
	}

	/* Read off the decoder rather than the config: 0/0 was asked for above, meaning "the file's
	 * own", and the decoder is what knows what that turned out to be. */
	const ma_uint32 decodedChannels = decoder.outputChannels;
	const ma_uint32 decodedSampleRate = decoder.outputSampleRate;

	ma_uint64 decodedFrameCount = 0;
	void* pcmFrames = decodeAllAndUninit(decoder, decodedFrameCount);
	if (pcmFrames == nullptr) {
		std::cerr << "[gl2d] failed to decode sound: " << path << std::endl;
		return;
	}

	adoptDecodedFrames(pcmFrames, decodedFrameCount, decodedChannels, decodedSampleRate);
}

SoundBuffer::SoundBuffer(const void* data, std::size_t sizeInBytes) {
	ma_decoder_config config = makeDecoderConfig();

	void* pcmFrames = nullptr;
	ma_uint64 decodedFrameCount = 0;
	if (ma_decode_memory(data, sizeInBytes, &config, &decodedFrameCount, &pcmFrames) != MA_SUCCESS) {
		std::cerr << "[gl2d] failed to decode sound from memory" << std::endl;
		return;
	}

	/* ma_decode_* writes the format it actually decoded to back into the config it was given, which
	 * is how the native channel count and sample rate come back out of the 0/0 asked for above. */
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
