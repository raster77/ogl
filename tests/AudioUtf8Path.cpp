#include "gl2d/AudioEngine.hpp"
#include "gl2d/Music.hpp"
#include "gl2d/SoundBuffer.hpp"
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	/*
	 * Paths are UTF-8. On Windows, miniaudio's narrow file functions end in fopen, which reads the
	 * bytes in the ANSI code page: a file under C:\Users\Élodie or Musique\Été did not open at all,
	 * while the same file under an ASCII name did. Copies the fixtures under an accented and a CJK
	 * name and loads them both ways. The SoundBuffer half needs no device and always runs; the
	 * Music half runs only if a playback device is reachable.
	 */
	namespace fs = std::filesystem;
	const std::string dirUtf8 = "build/utf8-\xC3\xA9t\xC3\xA9-\xE9\x9F\xB3"; /* "utf8-été-音" */
	const fs::path dir(std::u8string(dirUtf8.begin(), dirUtf8.end()));
	std::error_code error;
	fs::create_directories(dir, error);
	const std::string oggUtf8 = dirUtf8 + "/\xC3\xA9t\xC3\xA9.ogg";   /* "été.ogg" */
	const std::string wavUtf8 = dirUtf8 + "/\xE9\x9F\xB3.wav";         /* "音.wav" */
	fs::copy_file("assets/test-tone.ogg", fs::path(std::u8string(oggUtf8.begin(), oggUtf8.end())),
			fs::copy_options::overwrite_existing, error);
	fs::copy_file("assets/test-tone.wav", fs::path(std::u8string(wavUtf8.begin(), wavUtf8.end())),
			fs::copy_options::overwrite_existing, error);
	if (error) {
		std::printf("SKIP: could not copy the fixtures under a UTF-8 name (run from the repository root)\n");
		return 77;
	}

	gl2d::SoundBuffer ogg(oggUtf8);
	check("SoundBuffer opens an .ogg under a UTF-8 path", ogg.isValid());
	check("...and decodes all of it", ogg.getDuration().asSeconds() > 0.95f);
	gl2d::SoundBuffer wav(wavUtf8);
	check("SoundBuffer opens a .wav under a UTF-8 path", wav.isValid());

	gl2d::SoundBuffer missing(dirUtf8 + "/absent.ogg");
	check("a missing file under a UTF-8 path stays invalid", !missing.isValid());

	gl2d::AudioEngine engine;
	if (engine.isValid()) {
		gl2d::Music music(engine, oggUtf8);
		check("Music opens an .ogg under a UTF-8 path", music.isValid());
		check("...and knows its duration", music.getDuration().asSeconds() > 0.95f);
	} else {
		std::printf("  (no playback device: Music half skipped)\n");
	}

	fs::remove_all(dir, error);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
