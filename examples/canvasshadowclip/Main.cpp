#include "gl2d/Gl2d.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/*
 * Demonstrates Canvas's shadow properties (shadowColor/shadowBlur/shadowOffsetX/shadowOffsetY) and
 * clip(), the two items canvas.txt listed as the next reasonable priorities after antialiasing. See
 * Canvas.hpp's class documentation for exactly how shadows are approximated on top of this engine's
 * existing primitives -- a feathered echo of the same geometry, not the real API's true gaussian
 * blur -- and this example is built to show that approximation honestly rather than hide it.
 *
 * clip() itself is exact: on top of the RenderWindow::setScissor bounding-box rectangle it always
 * kept (a cheap fast-reject), an arbitrary path's own triangulated shape is also rasterized into a
 * stencil mask (see RenderWindow::beginClipMaskBuild) and tested per pixel, so a circle clip really
 * does mask its own bounding square's corners -- the bottom row's three panels exist to make that
 * visible: unclipped, clipped by a rect() (trivially exact, since a rectangle's bounding box already
 * *is* the rectangle -- the stencil mask adds nothing a rect() clip couldn't already do), and
 * clipped by an arc() circle, where the stencil mask is what actually earns its keep.
 *
 * Two rows:
 * - Shadows (top): a filled square, a stroked circle, filled text, outlined text, and a drawImage of
 *   a ring texture with a transparent hole, all sharing one animated shadow (blur and offset both
 *   pulse over time, so the approximation reads as a soft moving shadow rather than a static
 *   duplicate). The ring column exists specifically to show drawImage's shadow limitation: the
 *   shadow follows the image's destination *rectangle*, not its own alpha channel, so the ring's
 *   transparent center still casts a solid, blurred square behind it instead of a ring-shaped one.
 * - Clip (bottom): the same striped, scrolling panel drawn three times -- unclipped, clipped by an
 *   animated rect() path, and clipped by an arc() circle path. The circle panel's own outline is
 *   still drawn on top afterward, in yellow, unclipped -- now it traces exactly where the striping
 *   stops, rather than cutting across still-striped corners the way it used to.
 */

namespace {

constexpr int WINDOW_WIDTH = 1200;
constexpr int WINDOW_HEIGHT = 660;

constexpr float SHADOW_BLUR_MIN = 4.0f;
constexpr float SHADOW_BLUR_MAX = 22.0f;
constexpr float SHADOW_BLUR_SPEED = 0.9f;
constexpr float SHADOW_OFFSET_RADIUS = 10.0f;
constexpr float SHADOW_OFFSET_SPEED = 1.1f;

constexpr float SHADOW_ROW_Y = 150.0f;
constexpr float SHADOW_COL_0 = 130.0f;
constexpr float SHADOW_COL_SPACING = 220.0f;

constexpr float CLIP_ROW_Y = 380.0f;
constexpr float CLIP_COL_0 = 60.0f;
constexpr float CLIP_COL_SPACING = 260.0f;
constexpr float CLIP_PANEL_SIZE = 220.0f;
constexpr float CLIP_STRIPE_WIDTH = 22.0f;
constexpr float CLIP_STRIPE_SCROLL_SPEED = 40.0f;
constexpr float CLIP_INSET_MIN = 10.0f;
constexpr float CLIP_INSET_MAX = 50.0f;
constexpr float CLIP_INSET_SPEED = 1.4f;

constexpr int RING_TEXTURE_SIZE = 64;

constexpr gl2d::Color BACKGROUND_COLOR(18, 18, 24);
constexpr gl2d::Color SHADOW_COLOR(0, 0, 0, 190);
constexpr gl2d::Color SQUARE_COLOR(70, 160, 240);
constexpr gl2d::Color CIRCLE_COLOR(240, 90, 120);
constexpr gl2d::Color TEXT_COLOR(240, 220, 140);
constexpr gl2d::Color OUTLINE_FILL_COLOR(255, 245, 210);
constexpr gl2d::Color OUTLINE_STROKE_COLOR(150, 70, 200);
constexpr gl2d::Color RING_COLOR(250, 200, 90);
constexpr gl2d::Color LABEL_COLOR(150, 150, 165);
constexpr gl2d::Color TITLE_COLOR(200, 200, 215);
constexpr gl2d::Color CLIP_STRIPE_A(60, 200, 160);
constexpr gl2d::Color CLIP_STRIPE_B(30, 110, 100);
constexpr gl2d::Color CLIP_PANEL_OUTLINE_COLOR(230, 230, 230);
constexpr gl2d::Color CLIP_CIRCLE_OUTLINE_COLOR(255, 210, 90);

constexpr float LABEL_CHARACTER_SIZE = 16.0f;
constexpr float TITLE_CHARACTER_SIZE = 24.0f;

/**
 * Builds the drawImage shadow column's texture: an opaque ring on a fully transparent background,
 * RING_TEXTURE_SIZE square. Its transparent center and corners are the point -- see this file's
 * top-of-file documentation on what the ring is chosen to demonstrate about drawImage's shadow.
 */
std::shared_ptr<gl2d::Texture2D> buildRingTexture() {
	auto texture = std::make_shared<gl2d::Texture2D>(RING_TEXTURE_SIZE, RING_TEXTURE_SIZE);

	std::vector<uint8_t> texels(static_cast<std::size_t>(RING_TEXTURE_SIZE) * RING_TEXTURE_SIZE * 4,
			0);
	float center = static_cast<float>(RING_TEXTURE_SIZE) * 0.5f;
	float outerRadius = static_cast<float>(RING_TEXTURE_SIZE) * 0.46f;
	float innerRadius = static_cast<float>(RING_TEXTURE_SIZE) * 0.24f;

	for (int y = 0; y < RING_TEXTURE_SIZE; ++y) {
		for (int x = 0; x < RING_TEXTURE_SIZE; ++x) {
			float dx = (static_cast<float>(x) + 0.5f) - center;
			float dy = (static_cast<float>(y) + 0.5f) - center;
			float dist = std::sqrt(dx * dx + dy * dy);
			if (dist > outerRadius || dist < innerRadius) {
				continue;
			}

			std::size_t offset = (static_cast<std::size_t>(y) * RING_TEXTURE_SIZE
					+ static_cast<std::size_t>(x)) * 4;
			texels[offset + 0] = RING_COLOR.r;
			texels[offset + 1] = RING_COLOR.g;
			texels[offset + 2] = RING_COLOR.b;
			texels[offset + 3] = RING_COLOR.a;
		}
	}
	texture->setData(texels.data(), static_cast<uint32_t>(texels.size()));

	return texture;
}

/**
 * Draws a striped panel scrolling horizontally at `phase` -- the shared content every clip() column
 * crops, so the same moving stripes make it obvious at a glance exactly where each clip lets them
 * through and where it doesn't.
 */
void drawStripedPanel(gl2d::Canvas& canvas, float width, float height, float phase) {
	canvas.setFillColor(CLIP_STRIPE_B);
	canvas.fillRect(0.0f, 0.0f, width, height);

	canvas.setFillColor(CLIP_STRIPE_A);
	float start = -CLIP_STRIPE_WIDTH * 2.0f + std::fmod(phase, CLIP_STRIPE_WIDTH * 2.0f);
	for (float sx = start; sx < width; sx += CLIP_STRIPE_WIDTH * 2.0f) {
		canvas.fillRect(sx, 0.0f, CLIP_STRIPE_WIDTH, height);
	}
}

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d canvas shadow & clip", WINDOW_WIDTH, WINDOW_HEIGHT);
	gl2d::RenderWindow window(windowProps);
	gl2d::Canvas canvas(window);

	auto font = std::make_shared<gl2d::Font>("assets/Roboto-Regular.ttf");
	canvas.setFont(font);

	auto ringTexture = buildRingTexture();

	gl2d::Clock frameClock;
	float time = 0.0f;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			}
		}

		time += frameClock.restart().asSeconds();
		float blur = SHADOW_BLUR_MIN
				+ (std::sin(time * SHADOW_BLUR_SPEED) * 0.5f + 0.5f) * (SHADOW_BLUR_MAX - SHADOW_BLUR_MIN);
		float offsetAngle = time * SHADOW_OFFSET_SPEED;
		float offsetX = std::cos(offsetAngle) * SHADOW_OFFSET_RADIUS;
		float offsetY = std::sin(offsetAngle) * SHADOW_OFFSET_RADIUS + 6.0f;
		float stripePhase = time * CLIP_STRIPE_SCROLL_SPEED;
		float clipInset = CLIP_INSET_MIN
				+ (std::sin(time * CLIP_INSET_SPEED) * 0.5f + 0.5f) * (CLIP_INSET_MAX - CLIP_INSET_MIN);

		window.clear(BACKGROUND_COLOR);

		canvas.setCharacterSize(TITLE_CHARACTER_SIZE);
		canvas.setFillColor(TITLE_COLOR);
		canvas.fillText("Shadows -- shadowColor / shadowBlur / shadowOffsetX / shadowOffsetY", 30.0f,
				30.0f);

		/* One shared, animated shadow for every column below -- set once on the base state so each
		 * column's own save()/restore() pair inherits it, the same pattern examples/canvasshapes
		 * uses for its antialiasing toggle. */
		canvas.setShadowColor(SHADOW_COLOR);
		canvas.setShadowBlur(blur);
		canvas.setShadowOffsetX(offsetX);
		canvas.setShadowOffsetY(offsetY);

		/* fillRect. */
		canvas.save();
		canvas.translate(SHADOW_COL_0, SHADOW_ROW_Y);
		canvas.setFillColor(SQUARE_COLOR);
		canvas.fillRect(-45.0f, -45.0f, 90.0f, 90.0f);
		canvas.restore();

		/* stroke (circle). */
		canvas.save();
		canvas.translate(SHADOW_COL_0 + SHADOW_COL_SPACING, SHADOW_ROW_Y);
		canvas.beginPath();
		canvas.arc(0.0f, 0.0f, 45.0f, 0.0f, 2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setStrokeColor(CIRCLE_COLOR);
		canvas.setLineWidth(10.0f);
		canvas.stroke();
		canvas.restore();

		/* fillText. */
		canvas.save();
		canvas.translate(SHADOW_COL_0 + SHADOW_COL_SPACING * 2.0f, SHADOW_ROW_Y);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		canvas.setCharacterSize(46.0f);
		canvas.setFillColor(TEXT_COLOR);
		canvas.fillText("Aa", 0.0f, 0.0f);
		canvas.restore();

		/* strokeText + fillText (the outlined-text idiom). */
		canvas.save();
		canvas.translate(SHADOW_COL_0 + SHADOW_COL_SPACING * 3.0f, SHADOW_ROW_Y);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Middle);
		canvas.setCharacterSize(46.0f);
		canvas.setStrokeColor(OUTLINE_STROKE_COLOR);
		canvas.setLineWidth(4.0f);
		canvas.strokeText("Bb", 0.0f, 0.0f);
		canvas.setFillColor(OUTLINE_FILL_COLOR);
		canvas.fillText("Bb", 0.0f, 0.0f);
		canvas.restore();

		/* drawImage -- a ring with a transparent hole, so its shadow's rectangular silhouette (not
		 * following the texture's own alpha) is visible behind it rather than hidden by coincidence. */
		canvas.save();
		canvas.translate(SHADOW_COL_0 + SHADOW_COL_SPACING * 4.0f - 45.0f, SHADOW_ROW_Y - 45.0f);
		canvas.drawImage(ringTexture, 0.0f, 0.0f, 90.0f, 90.0f);
		canvas.restore();

		/* Off for everything from here on -- the clip() row below has nothing to do with shadows. */
		canvas.setShadowColor(gl2d::Color::NO_COLOR);

		canvas.setCharacterSize(LABEL_CHARACTER_SIZE);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Top);
		canvas.setFillColor(LABEL_COLOR);
		canvas.fillText("fillRect", SHADOW_COL_0, SHADOW_ROW_Y + 70.0f);
		canvas.fillText("stroke (circle)", SHADOW_COL_0 + SHADOW_COL_SPACING, SHADOW_ROW_Y + 70.0f);
		canvas.fillText("fillText", SHADOW_COL_0 + SHADOW_COL_SPACING * 2.0f, SHADOW_ROW_Y + 70.0f);
		canvas.fillText("strokeText + fillText", SHADOW_COL_0 + SHADOW_COL_SPACING * 3.0f,
				SHADOW_ROW_Y + 70.0f);
		canvas.fillText("drawImage (hole)", SHADOW_COL_0 + SHADOW_COL_SPACING * 4.0f,
				SHADOW_ROW_Y + 70.0f);

		canvas.setTextAlign(gl2d::TextAlign::Left);
		canvas.setTextBaseline(gl2d::TextBaseline::Alphabetic);
		canvas.setCharacterSize(TITLE_CHARACTER_SIZE);
		canvas.setFillColor(TITLE_COLOR);
		canvas.fillText("clip() -- exact, stencil-backed", 30.0f, 340.0f);

		/* Panel 1: unclipped reference. */
		canvas.save();
		canvas.translate(CLIP_COL_0, CLIP_ROW_Y);
		drawStripedPanel(canvas, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE, stripePhase);
		canvas.setStrokeColor(CLIP_PANEL_OUTLINE_COLOR);
		canvas.setLineWidth(2.0f);
		canvas.strokeRect(0.0f, 0.0f, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE);
		canvas.restore();

		/* Panel 2: an animated rect() clip. */
		canvas.save();
		canvas.translate(CLIP_COL_0 + CLIP_COL_SPACING, CLIP_ROW_Y);
		canvas.save();
		canvas.beginPath();
		canvas.rect(clipInset, clipInset, CLIP_PANEL_SIZE - clipInset * 2.0f,
				CLIP_PANEL_SIZE - clipInset * 2.0f);
		canvas.clip();
		drawStripedPanel(canvas, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE, stripePhase);
		canvas.restore();
		canvas.setStrokeColor(CLIP_PANEL_OUTLINE_COLOR);
		canvas.setLineWidth(2.0f);
		canvas.strokeRect(0.0f, 0.0f, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE);
		canvas.restore();

		/* Panel 3: a circle clip -- its own outline (drawn afterward, unclipped) now traces exactly
		 * where the stencil mask stops letting the striping through. */
		canvas.save();
		canvas.translate(CLIP_COL_0 + CLIP_COL_SPACING * 2.0f, CLIP_ROW_Y);
		canvas.save();
		canvas.beginPath();
		canvas.arc(CLIP_PANEL_SIZE * 0.5f, CLIP_PANEL_SIZE * 0.5f, CLIP_PANEL_SIZE * 0.42f, 0.0f,
				2.0f * gl2d::PI);
		canvas.closePath();
		canvas.clip();
		drawStripedPanel(canvas, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE, stripePhase);
		canvas.restore();
		canvas.setStrokeColor(CLIP_PANEL_OUTLINE_COLOR);
		canvas.setLineWidth(2.0f);
		canvas.strokeRect(0.0f, 0.0f, CLIP_PANEL_SIZE, CLIP_PANEL_SIZE);
		canvas.beginPath();
		canvas.arc(CLIP_PANEL_SIZE * 0.5f, CLIP_PANEL_SIZE * 0.5f, CLIP_PANEL_SIZE * 0.42f, 0.0f,
				2.0f * gl2d::PI);
		canvas.closePath();
		canvas.setStrokeColor(CLIP_CIRCLE_OUTLINE_COLOR);
		canvas.stroke();
		canvas.restore();

		canvas.setCharacterSize(LABEL_CHARACTER_SIZE);
		canvas.setTextAlign(gl2d::TextAlign::Center);
		canvas.setTextBaseline(gl2d::TextBaseline::Top);
		canvas.setFillColor(LABEL_COLOR);
		canvas.fillText("No clip", CLIP_COL_0 + CLIP_PANEL_SIZE * 0.5f,
				CLIP_ROW_Y + CLIP_PANEL_SIZE + 12.0f);
		canvas.fillText("rect() clip", CLIP_COL_0 + CLIP_COL_SPACING + CLIP_PANEL_SIZE * 0.5f,
				CLIP_ROW_Y + CLIP_PANEL_SIZE + 12.0f);
		canvas.fillText("circle clip -- exact",
				CLIP_COL_0 + CLIP_COL_SPACING * 2.0f + CLIP_PANEL_SIZE * 0.5f,
				CLIP_ROW_Y + CLIP_PANEL_SIZE + 12.0f);

		window.display();
	}

	return 0;
}
