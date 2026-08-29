#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <optional>

/*
 * Demonstrates gl2d::SdfFont/SdfText against gl2d::Font/Text side by side: the top line is a plain
 * bitmap Font scaled far past its bake size (Font::BAKED_PIXEL_HEIGHT, 48px) and blurs like any
 * upscaled bitmap; the bottom line is the same string as SdfText at the same on-screen size and
 * stays crisp, because its shader thresholds a distance field instead of sampling coverage. Both
 * pulse continuously so the difference is visible at every size, not just one snapshot.
 *
 * SdfText needs a TrueType (glyf-outline) font, hence assets/Roboto-Regular.ttf below rather than
 * assets/Fluctuation.otf (used for the bitmap half above): Fluctuation is a CFF-outline OpenType
 * font ("OTTO"), and this vendored stb_truetype's stbtt_GetGlyphSDF bakes CFF glyphs into garbled
 * block artifacts instead of letterforms -- verified while building this example, see SdfFont's
 * class Doxygen. Font/Text has no such restriction, which is why the top line still uses
 * Fluctuation.otf; the two lines are deliberately different fonts, not a rendering mismatch.
 *
 * Both caption labels use the bitmap Font, even the one describing the SDF row -- not an
 * inconsistency. A caption is exactly the case SdfFont's class Doxygen already calls out as a bitmap
 * font's strength ("simpler and cheaper for small, static text that never scales"): single-channel
 * SDF text (what stbtt_GetGlyphSDF bakes -- there is no multi-channel/MSDF baker here) reconstructs
 * thin strokes at small physical sizes less sharply than plain bitmap coverage antialiasing does --
 * verified side by side at 14px, where the SdfText line came out visibly softer, each stem carrying
 * a one-pixel halo where the bitmap's is fully opaque. SdfText's actual advantage -- staying crisp
 * under animation/scaling, and a free outline -- only shows up on the big line below each caption,
 * which is why that's the only place this example draws it.
 *
 * Controls:
 *   O          toggle the SDF text's outline (free -- same atlas, one extra shader threshold)
 *   Escape     quit
 */
static const char* SDF_FONT_PATH = "assets/Roboto-Regular.ttf";

int main() {
	gl2d::WindowProps windowProps("gl2d SDF text", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	auto bitmapFont = std::make_shared<gl2d::Font>("assets/Fluctuation.otf");
	auto sdfFont = std::make_shared<gl2d::SdfFont>(SDF_FONT_PATH);

	gl2d::Text bitmapText(bitmapFont, "gl2d");
	bitmapText.setColor(gl2d::Color(230, 90, 60));

	gl2d::SdfText sdfText(sdfFont, "gl2d");
	sdfText.setColor(gl2d::Color(80, 200, 230));
	sdfText.setOutlineColor(gl2d::Color::WHITE);

	gl2d::Text caption(bitmapFont, "Font/Text (bitmap, blurs past its 48px bake size) é a ù à", 26.0f);
	caption.setColor(gl2d::Color(180, 180, 180));
	caption.setPosition(gl2d::Vec2(40.0f, 40.0f));

	gl2d::Text sdfCaption(bitmapFont, "SdfFont/SdfText (distance field, stays crisp -- press O for outline)  é a ù à", 11.0f);
	sdfCaption.setColor(gl2d::Color(180, 180, 180));
	sdfCaption.setPosition(gl2d::Vec2(40.0f, 380.0f));

	bool outlineEnabled = false;

	const float margin = 40.0f;
	const float rowGap = 16.0f;
	const float sectionGap = 30.0f;
	float rotation = 0.f;
	float rotationSpeed = 100.f;

	gl2d::Clock appClock;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::O) {
					outlineEnabled = !outlineEnabled;
					/* Comfortably below SdfFont::PADDING (6 baked px): see setOutlineThickness's
					 * Doxygen -- a thickness at or past PADDING saturates into a near-solid block
					 * instead of a ring, since the distance field has no more room left to encode. */
					sdfText.setOutlineThickness(outlineEnabled ? 2.5f : 0.0f);
				}
			}
		}

		float time = appClock.getElapsedTime().asSeconds();
		float size = 140.0f + std::sin(time) * 80.0f;
		bitmapText.setCharacterSize(size);
		sdfText.setCharacterSize(size);
		sdfText.setOrigin(sdfText.getLocalBounds() * 0.5f);

		/* Each row is positioned from the previous row's actual measured bottom (getLocalBounds().y),
		 * not a fixed guess: `size` growing the big lines taller must never push them into the row
		 * below, so the layout is recomputed from real metrics every frame instead of hand-picked
		 * pixel offsets that would only hold for one size. */
		float y = margin;
		caption.setPosition(gl2d::Vec2(margin, y));
		y += caption.getLocalBounds().y + rowGap;

		bitmapText.setPosition(gl2d::Vec2(margin, y));
		y += bitmapText.getLocalBounds().y + sectionGap;

		sdfCaption.setPosition(gl2d::Vec2(margin, y));
		y += sdfCaption.getLocalBounds().y + rowGap;

		sdfText.setPosition(gl2d::Vec2(800.f, y));
		sdfText.setRotation(140.f * time);

		window.clear(gl2d::Color(20, 20, 28));
		window.draw(caption);
		window.draw(bitmapText);
		window.draw(sdfCaption);
		window.draw(sdfText);
		window.display();
	}

	return 0;
}
