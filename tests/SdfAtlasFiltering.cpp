/* Written while applying the minor point on `SdfFont.cpp:208` of ../code-review.md (mipmapper un
 * champ de distance), the re-evaluation that point asked for once 1.1 was fixed.
 *
 * SdfFont deliberately leaves its distance atlas unmipmapped. A mip level averages distances, and
 * the field is clamped -- everything past the SDF's spread reads 0 -- so downsampling a thin stem
 * averages it against saturated outside-values and drags it below the shader's edge threshold: the
 * stroke erodes rather than softening. This measures that, white on black, against the same string
 * rendered through the bitmap Font/Text path, and then turns mipmapping back on to confirm every
 * check here actually discriminates. */
#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

static const int WINDOW_WIDTH = 640;
static const int WINDOW_HEIGHT = 120;
static const char* SAMPLE = "Handgloves 123 mixed Case";

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-70s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

struct Coverage {
	double ink = 0.0;   /* sum of luminance / 255 over the whole window */
	int opaque = 0;     /* pixels above 247: glyph interiors that reach full coverage */
};

static Coverage readCoverage() {
	std::vector<unsigned char> pixels(static_cast<size_t>(WINDOW_WIDTH) * WINDOW_HEIGHT * 4);
	glReadPixels(0, 0, WINDOW_WIDTH, WINDOW_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

	Coverage coverage;
	for (size_t i = 0; i < pixels.size(); i += 4) {
		int value = pixels[i + 1];
		coverage.ink += value / 255.0;
		if (value > 247) ++coverage.opaque;
	}
	return coverage;
}

/* Draws one label and reads back what it covered. `offset` shifts it by a fraction of a pixel, for
 * the stability sweep below. */
template <typename TextType, typename FontType>
static Coverage renderLabel(gl2d::RenderWindow& window, const std::shared_ptr<FontType>& font,
		float size, float offset) {
	window.clear(gl2d::Color::BLACK);

	TextType text(font, SAMPLE, size);
	text.setColor(gl2d::Color::WHITE);
	text.setPosition(gl2d::Vec2(10.0f + offset, 20.0f + offset));
	window.draw(text);

	/* Text batches through the shared shader, so its quads are still pending here; setView flushes
	 * them (see tests/README.md, "Lire le framebuffer avant display()"). */
	window.setView(window.getView());

	Coverage coverage = readCoverage();
	window.display();
	return coverage;
}

/* Peak-to-peak spread of the ink, as a fraction of its mean, over one pixel of sub-pixel motion. */
static double subPixelSpread(gl2d::RenderWindow& window, const std::shared_ptr<gl2d::SdfFont>& font,
		float size) {
	double minimum = 0.0;
	double maximum = 0.0;
	double total = 0.0;
	static const int STEPS = 32;

	for (int step = 0; step < STEPS; ++step) {
		double ink = renderLabel<gl2d::SdfText>(window, font, size, step / static_cast<float>(STEPS)).ink;
		if (step == 0) {
			minimum = maximum = ink;
		} else {
			minimum = std::fmin(minimum, ink);
			maximum = std::fmax(maximum, ink);
		}
		total += ink;
	}

	double mean = total / STEPS;
	return mean > 0.0 ? (maximum - minimum) / mean : 0.0;
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("SdfAtlasFiltering", WINDOW_WIDTH, WINDOW_HEIGHT));

	/* Window creation fails with no display (headless CI, no X server); see tests/README.md. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	auto sdfFont = std::make_shared<gl2d::SdfFont>("assets/Roboto-Regular.ttf");
	auto bitmapFont = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	check("SdfFont bakes assets/Roboto-Regular.ttf", sdfFont->isValid());
	check("Font bakes the same file", bitmapFont->isValid());
	if (!sdfFont->isValid() || !bitmapFont->isValid()) {
		std::printf("\nTESTS FAILED\n");
		return 1;
	}

	std::printf("\nThe atlas SdfFont builds:\n");
	check("is not mipmapped", !sdfFont->getTexture()->isMipmapped());
	check("is single-channel (Format::Alpha)",
			sdfFont->getTexture()->getFormat() == gl2d::Texture2D::Format::Alpha);

	/* --- Coverage at 14px, the size SdfFont's class Doxygen compares the two paths at. --- */
	std::printf("\nCoverage of \"%s\" at 14px, white on black:\n", SAMPLE);
	Coverage bitmap = renderLabel<gl2d::Text>(window, bitmapFont, 14.0f, 0.0f);
	Coverage sdf = renderLabel<gl2d::SdfText>(window, sdfFont, 14.0f, 0.0f);
	std::printf("  Text    ink %8.1f   fully-opaque pixels %5d\n", bitmap.ink, bitmap.opaque);
	std::printf("  SdfText ink %8.1f   fully-opaque pixels %5d   (%+.1f%% vs Text)\n",
			sdf.ink, sdf.opaque, 100.0 * (sdf.ink - bitmap.ink) / bitmap.ink);

	/* A 0.5-thresholded distance field runs mildly *fatter* than coverage antialiasing at this size;
	 * what it must not do is come out thinner, which is what mipmapping produced (-28%). */
	check("SdfText is not thinner than Text (no erosion)", sdf.ink > 0.90 * bitmap.ink);
	check("SdfText is not grossly fatter than Text either", sdf.ink < 1.35 * bitmap.ink);
	check("glyph interiors still reach full opacity", sdf.opaque >= 5);

	/* --- Stability under sub-pixel motion, the usual argument *for* mipmapping. --- */
	std::printf("\nInk spread over one pixel of sub-pixel motion (32 offsets):\n");
	double spreadWithout = subPixelSpread(window, sdfFont, 12.0f);
	std::printf("  no mips   %5.2f%%\n", 100.0 * spreadWithout);

	/* --- Same measurements with mipmapping forced back on: the old behaviour, and the proof that
	 * the checks above discriminate rather than passing on anything. --- */
	sdfFont->getTexture()->setMipmapped(true);
	Coverage mipped = renderLabel<gl2d::SdfText>(window, sdfFont, 14.0f, 0.0f);
	double spreadWith = subPixelSpread(window, sdfFont, 12.0f);
	sdfFont->getTexture()->setMipmapped(false);

	std::printf("  mipmapped %5.2f%%\n", 100.0 * spreadWith);
	std::printf("\nWith mipmapping forced back on (the behaviour this point removed):\n");
	std::printf("  SdfText ink %8.1f   fully-opaque pixels %5d   (%+.1f%% vs Text)\n",
			mipped.ink, mipped.opaque, 100.0 * (mipped.ink - bitmap.ink) / bitmap.ink);

	check("mipmapping visibly erodes the same string", mipped.ink < 0.85 * bitmap.ink);
	/* Relative, not "== 0": how many pixels survive at full coverage depends on the driver's
	 * mip filtering (0 on the original machine, 3 against 23 on another), but losing most of
	 * them is the erosion itself. */
	check("mipmapping leaves almost no fully-opaque pixel", mipped.opaque * 4 < sdf.opaque);
	check("mipmapping is also the less stable of the two under motion",
			spreadWithout < 0.5 * spreadWith);

	if (failures == 0) {
		std::printf("\nALL TESTS PASSED\n");
		return 0;
	}
	std::printf("\n%d TEST(S) FAILED\n", failures);
	return 1;
}
