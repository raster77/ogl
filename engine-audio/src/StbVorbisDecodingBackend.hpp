#ifndef STBVORBISDECODINGBACKEND_HPP_
#define STBVORBISDECODINGBACKEND_HPP_

#include <miniaudio.h>

namespace gl2d {

/**
 * @brief The `ma_decoding_backend_vtable` bridging stb_vorbis into miniaudio's decoder, so `.ogg`
 * files decode through the same `ma_decoder`/`ma_resource_manager` machinery as miniaudio's
 * built-in WAV/FLAC/MP3 backends.
 *
 * One shared instance serves both plumbing points miniaudio exposes for a custom backend:
 * `AudioEngine` installs it into its `ma_resource_manager_config` (`Music`'s streaming path) and
 * `SoundBuffer` installs the same instance into its `ma_decoder_config` (its up-front full decode).
 * Both of them land on this vtable's *generic* `onInit`: the resource manager opens files itself
 * and only ever hands a custom backend abstract read/seek/tell callbacks, and `SoundBuffer` opens
 * its decoder with `ma_decoder_init_vfs(_w)`, which does the same. The vtable has no `onInitFile`
 * at all -- `ma_decoder_init_file` falls back to the VFS path without one -- so a bug in `onInit` is
 * a bug in every `.ogg` this engine can load, not just a streamed one. `onInitMemory` is reached by
 * `SoundBuffer`'s in-memory constructor.
 *
 * Why a bridge of our own rather than miniaudio's built-in vorbis decoder, which compiling
 * `stb_vorbis.c` header-only ahead of `MINIAUDIO_IMPLEMENTATION` would switch on (`MA_HAS_VORBIS`),
 * and which streams for real in stb_vorbis's push mode: that decoder reports every stream's length
 * as 0, which would break `getDuration()`, and its seek restarts from the beginning of the file.
 * This bridge instead reads the whole compressed file into memory when it opens -- a real cost for
 * `Music`, documented there -- in exchange for an exact length and a cheap seek. Don't "simplify"
 * it into `MA_HAS_VORBIS` without weighing that.
 *
 * Internal to `engine-audio` (it lives in `src/`, and miniaudio is a `PRIVATE` dependency): this
 * header includes `<miniaudio.h>`, which no consumer translation unit is meant to see.
 */
extern const ma_decoding_backend_vtable stbVorbisDecodingBackendVTable;

} /* namespace gl2d */

#endif /* STBVORBISDECODINGBACKEND_HPP_ */
