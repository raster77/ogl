#include "StbVorbisDecodingBackend.hpp"

/*
 * stb_vorbis.c is already compiled whole, once, into libstb.a (see libs/stb/CMakeLists.txt).
 * STB_VORBIS_HEADER_ONLY restricts this include to its declarations; omitting it here would
 * re-include the entire implementation into a second translation unit and produce duplicate-symbol
 * link errors against libstb.a.
 */
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <algorithm>
#include <array>
#include <climits>

namespace gl2d {

namespace {

/** @brief The four bytes every Ogg page -- and so every Ogg file -- starts with. */
constexpr std::array<unsigned char, 4> OGG_MAGIC = { 'O', 'g', 'g', 'S' };

/** @brief How much onInit reads before deciding whether a file is an Ogg at all. */
constexpr size_t FIRST_READ_SIZE = 4096;

/** @brief Wraps an open stb_vorbis handle as an ma_data_source. Its first member must be
 * ma_data_source_base, per ma_data_source_init's requirement. */
struct StbVorbisDataSource {
	ma_data_source_base ds;
	stb_vorbis* vorbis;

	/*
	 * The compressed bytes, when this data source opened from memory *we* allocated (onInit's
	 * drained stream -- see the comment there). stb_vorbis_open_memory does not copy what it is
	 * given: it keeps raw pointers into the caller's buffer for the whole life of the handle, so
	 * that buffer has to outlive the handle and be freed here rather than by whoever built it.
	 * Null when the handle reads caller-owned memory (onInitMemory), in which case there is nothing
	 * for us to free.
	 */
	unsigned char* ownedData;

	/*
	 * The next frame a read will return, counted here rather than asked of stb_vorbis:
	 * stb_vorbis_get_sample_offset is where the *decoder* stands -- "sample location of next frame
	 * to decode" -- which runs up to half a vorbis frame (~1024 samples) ahead of what has actually
	 * been handed out, the rest still sitting in stb_vorbis's own buffer. ma_decoder skips a seek
	 * whose target equals the reported cursor, so that drift made a seek landing exactly on a
	 * frame boundary a silent no-op; and stb reports -1, i.e. UINT64_MAX once widened, whenever its
	 * position is unknown. miniaudio's built-in vorbis backend keeps its own count for the same
	 * reason.
	 */
	ma_uint64 cursor;

	ma_uint32 channels;
	ma_uint32 sampleRate;
};

ma_result stbVorbisRead(ma_data_source* dataSource, void* framesOut, ma_uint64 frameCount, ma_uint64* framesRead) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(dataSource);
	/* stb_vorbis counts samples in an int, while miniaudio asks for any ma_uint64 -- and a full
	 * decode doubles its request every round, so a long enough SoundBuffer does get there. Reading
	 * fewer frames than requested is allowed; the caller just comes back for the rest. */
	const ma_uint64 framesToRead = std::min<ma_uint64>(frameCount, INT_MAX / source->channels);
	/* stb_vorbis_get_samples_short_interleaved already returns a frame count, not a sample count --
	 * dividing it by the channel count here would be a bug. */
	int framesDecoded = stb_vorbis_get_samples_short_interleaved(source->vorbis, static_cast<int>(source->channels),
			static_cast<short*>(framesOut), static_cast<int>(framesToRead * source->channels));
	source->cursor += static_cast<ma_uint64>(framesDecoded);
	if (framesRead != nullptr) {
		*framesRead = static_cast<ma_uint64>(framesDecoded);
	}

	/*
	 * Reporting MA_SUCCESS with zero frames is not a harmless approximation of the end of the
	 * stream. ma_data_source_read_pcm_frames_within_range does convert that pair into MA_AT_END on
	 * the normal read path, but the read-and-discard path behind a forward seek
	 * (ma_data_source_read_pcm_frames_from_backend, with a null output buffer) loops until the
	 * requested frame count is reached and only ever breaks on a non-MA_SUCCESS result -- so a
	 * seek past the end would spin forever, on the audio thread. See tests/VorbisDecoderAtEnd.cpp.
	 */
	return framesDecoded > 0 ? MA_SUCCESS : MA_AT_END;
}

ma_result stbVorbisSeek(ma_data_source* dataSource, ma_uint64 frameIndex) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(dataSource);
	/* stb_vorbis addresses samples with an unsigned int: casting a larger index down would seek
	 * somewhere else entirely, without a word. */
	if (frameIndex > UINT_MAX) {
		return MA_INVALID_ARGS;
	}
	if (!stb_vorbis_seek(source->vorbis, static_cast<unsigned int>(frameIndex))) {
		return MA_ERROR;
	}
	source->cursor = frameIndex;
	return MA_SUCCESS;
}

ma_result stbVorbisGetDataFormat(ma_data_source* dataSource, ma_format* format, ma_uint32* channels,
		ma_uint32* sampleRate, ma_channel* channelMap, size_t channelMapCap) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(dataSource);
	if (format != nullptr) {
		*format = ma_format_s16;
	}
	if (channels != nullptr) {
		*channels = source->channels;
	}
	if (sampleRate != nullptr) {
		*sampleRate = source->sampleRate;
	}
	if (channelMap != nullptr) {
		/*
		 * Filling this is not optional, and leaving it alone is not a harmless omission: the caller
		 * hands over a buffer it has not initialized, and MA_CHANNEL_NONE is 0, so an untouched map
		 * reads as "every channel routes nowhere" -- ma_decoder's converter then produces perfect
		 * silence, at the right frame count, for anything with more than one channel. Mono hides it
		 * entirely, since a 1->1 conversion never consults the map. Vorbis's own channel order is
		 * the right standard to declare here, and it is what miniaudio's built-in vorbis backend
		 * declares too. See tests/SoundBufferStereoDecoding.cpp.
		 */
		ma_channel_map_init_standard(ma_standard_channel_map_vorbis, channelMap, channelMapCap, source->channels);
	}
	return MA_SUCCESS;
}

ma_result stbVorbisGetCursor(ma_data_source* dataSource, ma_uint64* cursor) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(dataSource);
	*cursor = source->cursor;
	return MA_SUCCESS;
}

ma_result stbVorbisGetLength(ma_data_source* dataSource, ma_uint64* length) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(dataSource);
	/* stb_vorbis answers 0 when it cannot find the last page. That means "unknown", not "empty",
	 * and miniaudio has a result code for exactly that. */
	*length = static_cast<ma_uint64>(stb_vorbis_stream_length_in_samples(source->vorbis));
	return *length != 0 ? MA_SUCCESS : MA_NOT_IMPLEMENTED;
}

ma_result stbVorbisSetLooping(ma_data_source* /*dataSource*/, ma_bool32 /*isLooping*/) {
	/* Looping is handled one layer up by ma_sound_set_looping; the decoder itself has no notion of
	 * it, so there is nothing to do here beyond reporting success. */
	return MA_SUCCESS;
}

const ma_data_source_vtable stbVorbisDataSourceVTable = {
	stbVorbisRead,
	stbVorbisSeek,
	stbVorbisGetDataFormat,
	stbVorbisGetCursor,
	stbVorbisGetLength,
	stbVorbisSetLooping,
	0
};

/**
 * Maps stb_vorbis's own failure code onto the closest ma_result. Worth the switch because miniaudio
 * surfaces whatever comes back here to the caller, and "not an ogg at all" (the expected answer for
 * every WAV/FLAC/MP3 this backend is offered before the built-in ones get their turn) reads very
 * differently from "out of memory" in a log.
 */
ma_result translateVorbisError(int error) {
	switch (error) {
		case VORBIS_outofmem:
			return MA_OUT_OF_MEMORY;
		case VORBIS_file_open_failure:
			return MA_DOES_NOT_EXIST;
		case VORBIS_feature_not_supported:
		case VORBIS_too_many_channels:
			return MA_NOT_IMPLEMENTED;
		default:
			/* Every remaining code describes a stream this backend cannot read -- truncated,
			 * corrupt, or simply not vorbis. miniaudio treats any failure the same way, moving on
			 * to the next backend in the list, so the distinction is for the reader only. */
			return MA_INVALID_FILE;
	}
}

/**
 * Takes ownership of `vorbis` and, when non-null, of `ownedData` -- the heap block the handle
 * reads through -- and frees both on every failure path, so a caller only has to hand them over
 * once and never unwinds them itself.
 */
ma_result wrapHandle(stb_vorbis* vorbis, int vorbisError, unsigned char* ownedData,
		const ma_allocation_callbacks* allocationCallbacks, ma_data_source** backend) {
	if (vorbis == nullptr) {
		ma_free(ownedData, allocationCallbacks);
		return translateVorbisError(vorbisError);
	}

	auto* source = static_cast<StbVorbisDataSource*>(ma_malloc(sizeof(StbVorbisDataSource), allocationCallbacks));
	if (source == nullptr) {
		stb_vorbis_close(vorbis);
		ma_free(ownedData, allocationCallbacks);
		return MA_OUT_OF_MEMORY;
	}

	stb_vorbis_info info = stb_vorbis_get_info(vorbis);
	source->vorbis = vorbis;
	source->ownedData = ownedData;
	source->cursor = 0;
	source->channels = static_cast<ma_uint32>(info.channels);
	source->sampleRate = info.sample_rate;

	ma_data_source_config config = ma_data_source_config_init();
	config.vtable = &stbVorbisDataSourceVTable;

	ma_result result = ma_data_source_init(&config, &source->ds);
	if (result != MA_SUCCESS) {
		stb_vorbis_close(vorbis);
		ma_free(ownedData, allocationCallbacks);
		ma_free(source, allocationCallbacks);
		return result;
	}

	*backend = reinterpret_cast<ma_data_source*>(source);
	return MA_SUCCESS;
}

ma_result onInit(void* /*userData*/, ma_read_proc onRead, ma_seek_proc /*onSeek*/, ma_tell_proc /*onTell*/,
		void* readSeekTellUserData, const ma_decoding_backend_config* /*config*/,
		const ma_allocation_callbacks* allocationCallbacks, ma_data_source** backend) {
	/*
	 * This generic onInit is the path *both* consumers take: the resource manager's streaming one
	 * (Music), and -- less obviously -- SoundBuffer's up-front full decode, which opens its decoder
	 * with ma_decoder_init_vfs(_w) and therefore goes through the abstract read/seek callbacks too.
	 * This backend has no onInitFile at all (see the vtable below). Either way what we get is
	 * abstract read/seek callbacks over an already-opened file -- no path, no FILE*. stb_vorbis has no pull-based "arbitrary read callback" API to hand those to directly; its
	 * only openers are stb_vorbis_open_filename/open_memory/open_file(FILE*), and its alternative
	 * push-data mode is a fundamentally different, harder-to-seek shape. So the compressed .ogg
	 * bytes (typically 5-10x smaller than the PCM they decode to) are drained into one heap buffer
	 * up front, then handed to stb_vorbis_open_memory below -- reusing onInitMemory's own wrapping
	 * path rather than writing a second, seek-capable incremental parser. True incremental
	 * streaming decode is a documented future enhancement, not implemented here.
	 *
	 * That buffer must then be handed to the data source to own, which is why it is an ma_malloc
	 * block passed to wrapHandle: stb_vorbis_open_memory keeps raw pointers into what it is given
	 * rather than copying it, so the drained bytes have to outlive this function. Draining into a
	 * local std::vector, as this once did, left the decoder pointing into freed memory for every
	 * subsequent read -- silently, since the freed block usually still holds the right bytes. See
	 * tests/VorbisDecoderBufferLifetime.cpp.
	 *
	 * The bytes are drained straight into that block, grown by ma_realloc, rather than into a
	 * std::vector copied over at the end: the copy held the file twice at its peak, plus a memcpy
	 * of all of it. What this still costs a Music is documented on its constructor: the
	 * whole compressed file is read into RAM, synchronously, before the first sample plays.
	 */
	unsigned char* compressed = nullptr;
	size_t size = 0;
	size_t capacity = 0;
	for (;;) {
		if (capacity - size < FIRST_READ_SIZE) {
			const size_t newCapacity = capacity == 0 ? 64 * 1024 : capacity * 2;
			auto* grown = static_cast<unsigned char*>(ma_realloc(compressed, newCapacity, allocationCallbacks));
			if (grown == nullptr) {
				ma_free(compressed, allocationCallbacks);
				return MA_OUT_OF_MEMORY;
			}
			compressed = grown;
			capacity = newCapacity;
		}

		/* The first read is kept to one small chunk, so a file refused on its magic below costs
		 * 4KB of reading, not a whole first block's worth. */
		const size_t bytesToRead = size == 0 ? FIRST_READ_SIZE : capacity - size;
		size_t bytesRead = 0;
		ma_result readResult = onRead(readSeekTellUserData, compressed + size, bytesToRead, &bytesRead);
		size += bytesRead;

		/*
		 * Give up on the first chunk if this is not an Ogg container at all. miniaudio offers a
		 * custom backend every file *before* its own built-in ones, so without this test a .wav,
		 * .mp3 or .flac gets read from disk in full and held in memory -- twice over, back when the
		 * drain went through a vector copied at the end -- purely to let stb_vorbis say "not mine".
		 * Measured on a 16MB flac: 36MB of peak RSS against 19MB with this test in place, plus a
		 * whole extra pass over the file. Four bytes settle it, and miniaudio seeks the stream back
		 * to the start before trying the next backend, so bailing here costs the next one nothing.
		 */
		if (size >= OGG_MAGIC.size() && !std::equal(OGG_MAGIC.begin(), OGG_MAGIC.end(), compressed)) {
			ma_free(compressed, allocationCallbacks);
			return MA_INVALID_FILE;
		}

		/* Stop on the end of the stream, not on a short read: a read callback is allowed to return
		 * fewer bytes than asked for and still have more to give, and treating that as the end
		 * would truncate the file silently. The zero-byte case covers a callback that signals the
		 * end that way rather than with MA_AT_END, so the loop always terminates. */
		if (readResult != MA_SUCCESS || bytesRead == 0) {
			break;
		}
	}

	/* stb_vorbis takes the length as an int. */
	if (size > static_cast<size_t>(INT_MAX)) {
		ma_free(compressed, allocationCallbacks);
		return MA_TOO_BIG;
	}

	int error = 0;
	stb_vorbis* vorbis = stb_vorbis_open_memory(compressed, static_cast<int>(size), &error, nullptr);
	return wrapHandle(vorbis, error, compressed, allocationCallbacks, backend);
}

ma_result onInitMemory(void* /*userData*/, const void* data, size_t dataSize, const ma_decoding_backend_config* /*config*/,
		const ma_allocation_callbacks* allocationCallbacks, ma_data_source** backend) {
	int error = 0;
	/*
	 * `data` belongs to the caller, who miniaudio's own ma_decoder_init_memory contract already
	 * requires to keep it alive for the decoder's lifetime -- so, unlike onInit's drained stream,
	 * there is nothing for the data source to own or free here.
	 */
	if (dataSize > static_cast<size_t>(INT_MAX)) {
		return MA_TOO_BIG;
	}
	stb_vorbis* vorbis = stb_vorbis_open_memory(static_cast<const unsigned char*>(data), static_cast<int>(dataSize), &error, nullptr);
	return wrapHandle(vorbis, error, nullptr, allocationCallbacks, backend);
}

void onUninit(void* /*userData*/, ma_data_source* backend, const ma_allocation_callbacks* allocationCallbacks) {
	auto* source = reinterpret_cast<StbVorbisDataSource*>(backend);
	stb_vorbis_close(source->vorbis);
	ma_data_source_uninit(&source->ds);
	ma_free(source->ownedData, allocationCallbacks);
	ma_free(source, allocationCallbacks);
}

} /* namespace */

const ma_decoding_backend_vtable stbVorbisDecodingBackendVTable = {
	onInit,
	/* No onInitFile/onInitFileW: nothing in this module reaches them (see the header), and
	 * ma_decoder_init_file(_w) falls back to its VFS path -- hence to onInit -- when they are null,
	 * so leaving them out loses no file this backend can read. */
	nullptr,
	nullptr,
	onInitMemory,
	onUninit
};

} /* namespace gl2d */
