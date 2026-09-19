/* Written while applying todo-engine.md (point n°2 of audio-engine-cr.md, carried over to engine).
 *
 * Paths are UTF-8. On Windows, engine's loaders handed the std::string to a narrow API ending in
 * fopen -- stbi_load for Texture2D, std::ifstream(std::string) for Font and SdfFont -- which reads
 * the bytes in the ANSI code page: a file under C:\Users\Élodie or Images\Été did not open at all,
 * while the same file under an ASCII name did. Copies the fixtures under an accented and a CJK name
 * and loads them both ways. The first half (stbi_load and readFontFile, the two calls the loaders
 * sit on) needs no GL context and always runs; the second builds the real Texture2D, Font and
 * SdfFont, and runs only if a window can be created. On Linux it passes with or without the fix,
 * since fopen takes UTF-8 there already. */
#include "gl2d/Gl2d.hpp"
#include "gl2d/FontFile.hpp"
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

/* Declared by hand rather than through stb_image.h, so the tests' build loop needs no -Ilibs/stb:
 * the definitions are in libstb.a, which every test already links. */
extern "C" unsigned char* stbi_load(const char* filename, int* x, int* y, int* channels,
		int desiredChannels);
extern "C" void stbi_image_free(void* data);

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-60s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static std::filesystem::path fromUtf8(const std::string& utf8) {
	return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

int main() {
	namespace fs = std::filesystem;
	const std::string dirUtf8 = "build/utf8-\xC3\xA9t\xC3\xA9-\xE9\x9F\xB3"; /* "utf8-été-音" */
	std::error_code error;
	fs::create_directories(fromUtf8(dirUtf8), error);
	const std::string pngUtf8 = dirUtf8 + "/\xC3\xA9t\xC3\xA9.png"; /* "été.png" */
	const std::string ttfUtf8 = dirUtf8 + "/\xE9\x9F\xB3.ttf";      /* "音.ttf" */
	fs::copy_file("assets/spritesheet.png", fromUtf8(pngUtf8), fs::copy_options::overwrite_existing,
			error);
	if (!error) {
		fs::copy_file("assets/Roboto-Regular.ttf", fromUtf8(ttfUtf8),
				fs::copy_options::overwrite_existing, error);
	}
	if (error) {
		std::printf("SKIP: could not copy the fixtures under a UTF-8 name (run from the repository root)\n");
		return 77;
	}

	/* No GL context needed: the two calls the loaders are built on. */
	int width = 0, height = 0, channels = 0;
	unsigned char* pixels = stbi_load(pngUtf8.c_str(), &width, &height, &channels, 4);
	check("stbi_load opens a .png under a UTF-8 path", pixels != nullptr);
	check("...and reads its full size (640x470)", width == 640 && height == 470);
	stbi_image_free(pixels);

	std::vector<unsigned char> fontData;
	check("readFontFile opens a .ttf under a UTF-8 path", gl2d::readFontFile(ttfUtf8, fontData));
	check("...and reads all of it",
			fontData.size() == static_cast<size_t>(fs::file_size("assets/Roboto-Regular.ttf", error)));

	std::vector<unsigned char> missingData;
	check("a missing file under a UTF-8 path fails cleanly",
			!gl2d::readFontFile(dirUtf8 + "/absent.ttf", missingData));
	check("invalid UTF-8 fails cleanly rather than throwing",
			!gl2d::readFontFile("build/\xFF\xFE.ttf", missingData));

	/* The full loaders, if a GL context is available. */
	{
		gl2d::RenderWindow window(gl2d::WindowProps("EngineUtf8Path", 64, 64));
		if (!window.getNativeWindow()) {
			std::printf("  (no GL context: Texture2D/Font/SdfFont half skipped)\n");
		} else {
			gl2d::Texture2D texture(pngUtf8);
			check("Texture2D loads under a UTF-8 path", texture.isValid());
			check("...at its full size (640x470)",
					texture.getWidth() == 640 && texture.getHeight() == 470);
			gl2d::Font font(ttfUtf8);
			check("Font loads under a UTF-8 path", font.isValid());
			gl2d::SdfFont sdfFont(ttfUtf8);
			check("SdfFont loads under a UTF-8 path", sdfFont.isValid());
		}
	}

	fs::remove_all(fromUtf8(dirUtf8), error);

	std::printf(fails == 0 ? "PASS\n" : "FAIL\n");
	return fails == 0 ? 0 : 1;
}
