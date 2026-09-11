#include "gl2d/SoundBuffer.hpp"
#include "gl2d/StbVorbisDecodingBackend.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/** Dominant frequency of one channel, by zero crossings -- enough to tell a 440Hz tone from a
 * 660Hz one, which is all this fixture asks. */
static double dominantHz(const std::vector<short>& interleaved, size_t channel, size_t channels,
		unsigned sampleRate) {
	size_t frames = interleaved.size() / channels;
	size_t crossings = 0;
	for (size_t i = 1; i < frames; ++i) {
		bool wasNegative = interleaved[(i - 1) * channels + channel] < 0;
		bool isNegative = interleaved[i * channels + channel] < 0;
		if (wasNegative != isNegative) {
			++crossings;
		}
	}
	return frames == 0 ? 0.0 : static_cast<double>(crossings) * sampleRate / (2.0 * static_cast<double>(frames));
}

static double rms(const std::vector<short>& interleaved, size_t channel, size_t channels) {
	size_t frames = interleaved.size() / channels;
	double sumOfSquares = 0.0;
	for (size_t i = 0; i < frames; ++i) {
		double sample = interleaved[i * channels + channel];
		sumOfSquares += sample * sample;
	}
	return frames == 0 ? 0.0 : std::sqrt(sumOfSquares / static_cast<double>(frames));
}

int main() {
	/*
	 * No AudioEngine/playback device needed. Never skips.
	 *
	 * Every other fixture in this suite is mono, which makes the whole suite blind to a class of
	 * bug: with one channel, frames and samples are the same number and the converter never routes
	 * anything, so a channel count used as a sample count, a channel map left unfilled, or a
	 * mis-strided interleave all look exactly like correct output. assets/test-tone-stereo.ogg
	 * exists for that: one second, 44.1kHz, 440Hz in the left channel and 660Hz in the right, so
	 * the two are told apart by their content and not merely counted.
	 *
	 * It was written for a real one. stbVorbisGetDataFormat ignored the channel map miniaudio
	 * handed it; MA_CHANNEL_NONE is 0, so the untouched buffer read as "every channel routes
	 * nowhere" and ma_decoder's converter emitted perfect silence -- the right frame count, the
	 * right duration, every sample zero -- for every stereo .ogg the project could load.
	 */
	gl2d::SoundBuffer buffer("assets/test-tone-stereo.ogg");
	check("assets/test-tone-stereo.ogg decodes", buffer.isValid());
	if (!buffer.isValid()) {
		std::printf("FAIL\n");
		return 1;
	}
	check("channel count is 2", buffer.getChannelCount() == 2);
	check("sample rate is 44100 Hz", buffer.getSampleRate() == 44100);
	check("duration is close to 1.0s", std::fabs(buffer.getDuration().asSeconds() - 1.0f) < 0.05f);

	/*
	 * SoundBuffer keeps its samples private (only Sound reaches them), so the content checks go
	 * through the very call SoundBuffer makes internally -- ma_decode_file with this project's
	 * vorbis backend installed -- rather than around it. That is also exactly where the silence
	 * appeared: reading the backend's data source directly was correct all along, and only the
	 * decoder's conversion stage on top of it lost the audio.
	 */
	const ma_decoding_backend_vtable* customBackends[] = { &gl2d::stbVorbisDecodingBackendVTable };
	ma_decoder_config config = ma_decoder_config_init(ma_format_s16, 0, 0);
	config.ppCustomBackendVTables = const_cast<ma_decoding_backend_vtable**>(customBackends);
	config.customBackendCount = 1;

	void* pcmFrames = nullptr;
	ma_uint64 frameCount = 0;
	check("the same decode through ma_decode_file succeeds",
			ma_decode_file("assets/test-tone-stereo.ogg", &config, &frameCount, &pcmFrames) == MA_SUCCESS);
	if (pcmFrames == nullptr) {
		std::printf("FAIL\n");
		return 1;
	}
	std::vector<short> samples(static_cast<const short*>(pcmFrames),
			static_cast<const short*>(pcmFrames) + frameCount * config.channels);
	ma_free(pcmFrames, nullptr);

	check("it decodes 2 interleaved channels", config.channels == 2);
	check("it decodes about a second of frames",
			frameCount > 43000 && frameCount < 44200);

	double rmsLeft = rms(samples, 0, 2);
	double rmsRight = rms(samples, 1, 2);
	std::printf("      left: %.1f Hz, RMS %.0f | right: %.1f Hz, RMS %.0f\n",
			dominantHz(samples, 0, 2, 44100), rmsLeft, dominantHz(samples, 1, 2, 44100), rmsRight);

	/* The check that would have caught the bug, and the reason it is stated per channel: a
	 * converter routing nothing zeroes every channel at once. */
	check("the left channel is not silent", rmsLeft > 100.0);
	check("the right channel is not silent", rmsRight > 100.0);

	/* Content, not just presence -- these tell a swapped, duplicated or mis-strided interleave from
	 * a correct one, which an amplitude check alone cannot. */
	check("the left channel carries the 440 Hz tone",
			std::fabs(dominantHz(samples, 0, 2, 44100) - 440.0) < 10.0);
	check("the right channel carries the 660 Hz tone",
			std::fabs(dominantHz(samples, 1, 2, 44100) - 660.0) < 10.0);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
