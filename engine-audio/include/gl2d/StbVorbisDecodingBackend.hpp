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
 * `SoundBuffer` installs the same instance into its one-shot `ma_decoder_config` (its up-front full
 * decode). Both of them land on this vtable's *generic* `onInit`, not on `onInitFile`: the resource
 * manager opens files itself and only ever hands a custom backend abstract read/seek/tell
 * callbacks, and `ma_decode_file` goes through `ma_decoder_init_vfs`, which does the same. Only
 * `ma_decoder_init_file` reaches `onInitFile`, and nothing in this module calls it -- so a bug
 * confined to `onInit` is a bug in every `.ogg` this engine can load, not just a streamed one.
 * `onInitMemory` is reached by `SoundBuffer`'s in-memory constructor. Not included in
 * `Gl2dAudio.hpp`: unlike the rest of this module's public headers, this one includes
 * `<miniaudio.h>` directly, since hiding that dependency is exactly what keeping it out of the
 * umbrella header is for.
 */
extern const ma_decoding_backend_vtable stbVorbisDecodingBackendVTable;

} /* namespace gl2d */

#endif /* STBVORBISDECODINGBACKEND_HPP_ */
