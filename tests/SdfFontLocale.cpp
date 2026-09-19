/* engine-cr.md, 2.2: SdfFont baked its on-edge threshold into the fragment shader through
 * std::to_string(float), which goes through %f and so honours LC_NUMERIC. Under a locale with a
 * decimal comma the shader read `const float ONEDGE = 0,705882;`, failed to compile, and every
 * SdfFont built afterwards was invalid. Switches the C locale to French, checks the switch really
 * produces a comma (skips otherwise: the bug cannot be exercised without one), then builds a font. */
#include "gl2d/Gl2d.hpp"
#include <clocale>
#include <cstdio>
#include <cstring>

int main() {
	gl2d::WindowProps props("SdfFontLocale", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	const char* candidates[] = {"fr_FR.UTF-8", "fr_FR.utf8", "fr_FR", "French_France.1252", "fr-FR",
			"de_DE.UTF-8", "German_Germany.1252"};
	const char* chosen = nullptr;
	for (const char* name : candidates) {
		if (std::setlocale(LC_ALL, name)) {
			chosen = name;
			break;
		}
	}

	char formatted[32];
	std::snprintf(formatted, sizeof(formatted), "%f", 0.5);
	if (!chosen || !std::strchr(formatted, ',')) {
		std::printf("SKIP: no locale with a decimal comma is installed\n");
		return 77;
	}
	std::printf("locale %s formats 0.5 as \"%s\"\n", chosen, formatted);

	gl2d::SdfFont font("assets/Roboto-Regular.ttf");
	std::setlocale(LC_ALL, "C");

	bool ok = font.isValid() && font.getShader() && font.getShader()->isValid();
	std::printf("  %-58s %s\n", "SdfFont built under that locale is valid", ok ? "OK" : "FAIL");
	std::printf(ok ? "PASS\n" : "FAIL (1)\n");
	return ok ? 0 : 1;
}
