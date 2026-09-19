#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/*
 * Port of sketch-p5 (see the repo root): a planet and its ring, both built from the same
 * parametric point cloud sampled at two different index ranges (even indices for the planet, odd
 * for the ring) rather than two different shapes. `r`/`a` below are lifted unchanged from the
 * original's `drawPoints` -- the wobbling, self-intersecting orbit they trace is exactly what
 * gives the point cloud its "planet" and "ring" silhouettes, not something a comment can usefully
 * simplify.
 *
 * The original leans on p5's `background(0, 40)` for fading trails: a translucent black rectangle
 * drawn over the previous frame every frame. `RenderWindow::clear` has no translucent form -- it
 * always replaces the whole framebuffer -- so the same effect is rebuilt the way the boids example
 * builds it (see examples/boids/TrailBuffer.hpp): accumulate into an offscreen target that is never
 * cleared, only dimmed a little each frame by a shader (multiply-and-subtract, since multiplying
 * alone stalls in 8-bit and never reaches zero). This example needs none of that one's camera
 * reprojection -- the view here never moves -- so TrailLayer below is the same idea with that part
 * left out.
 */

namespace {

constexpr uint32_t PLANET_POINT_COUNT = 20000;
constexpr uint32_t RING_POINT_COUNT = 9000;

/* The original's `counter += 0.015` runs once per drawn frame, targeting p5's ~60 FPS default; this
 * is that same rate expressed per second (0.015 * 60) so the animation's speed does not depend on
 * the monitor's refresh rate. */
constexpr float COUNTER_SPEED = 0.9f;

const char* FADE_FRAGMENT_SOURCE = R"(#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Fade;
uniform float u_Floor;

void main()
{
	vec4 source = texture(u_Texture, v_TexCoord);
	o_Color = vec4(max(source.rgb * u_Fade - vec3(u_Floor), vec3(0.0)), source.a * u_Fade);
}
)";

/* Side length of the soft-dot texture PlanetField stamps every point with -- see the comment on
 * makeDotTexture below. */
constexpr uint32_t DOT_TEXTURE_SIZE = 32;

/**
 * @brief Builds a small single-channel texture holding one soft, anti-aliased disc: a solid center
 * fading to transparent over its last few texels.
 *
 * `PlanetField` used to give every point its own `CircleShape` -- correct, but each one is a
 * separate, unbatched `glDrawArrays` (see `RenderWindow::drawCircle`'s Doxygen), so tens of
 * thousands of points per frame meant tens of thousands of draw calls. Stamping this texture onto a
 * `Sprite` instead turns every point into a quad, which *does* batch through `RenderWindow::drawQuad`
 * -- the whole point cloud becomes a handful of draw calls instead of one per point. `Format::Alpha`
 * keeps it to one byte per texel, the same trick `Font`'s coverage atlas uses, since color comes
 * from each point's tint rather than the texture.
 */
std::shared_ptr<gl2d::Texture2D> makeDotTexture() {
	std::vector<uint8_t> pixels(static_cast<size_t>(DOT_TEXTURE_SIZE) * DOT_TEXTURE_SIZE);

	float center = (static_cast<float>(DOT_TEXTURE_SIZE) - 1.0f) / 2.0f;
	float maxRadius = static_cast<float>(DOT_TEXTURE_SIZE) / 2.0f;
	constexpr float SOLID_EDGE = 0.85f; /* fraction of the radius that stays fully opaque */

	for (uint32_t y = 0; y < DOT_TEXTURE_SIZE; ++y) {
		for (uint32_t x = 0; x < DOT_TEXTURE_SIZE; ++x) {
			float dx = static_cast<float>(x) - center;
			float dy = static_cast<float>(y) - center;
			float distance = std::sqrt(dx * dx + dy * dy) / maxRadius;

			float t = std::clamp((distance - SOLID_EDGE) / (1.0f - SOLID_EDGE), 0.0f, 1.0f);
			float alpha = 1.0f - t * t * (3.0f - 2.0f * t); /* smoothstep falloff */

			pixels[static_cast<size_t>(y) * DOT_TEXTURE_SIZE + x] = static_cast<uint8_t>(alpha * 255.0f);
		}
	}

	auto texture = std::make_shared<gl2d::Texture2D>(DOT_TEXTURE_SIZE, DOT_TEXTURE_SIZE, gl2d::Texture2D::Format::Alpha);
	texture->setData(pixels.data(), static_cast<uint32_t>(pixels.size()));
	return texture;
}

/**
 * @brief A persistent accumulation buffer that turns anything drawn through it into fading trails,
 * the same technique `boids::TrailBuffer` uses, minus the camera reprojection that one needs and
 * this fixed-view demo does not.
 *
 * The trail is not geometry: nothing remembers where a point has been. Each frame dims a copy of
 * everything drawn so far and lays the new frame's points over it, so old points fade out at a
 * fixed rate no matter how many are drawn.
 */
class TrailLayer {
public:
	TrailLayer(gl2d::RenderWindow& window, uint32_t width, uint32_t height) {
		fadeShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(), FADE_FRAGMENT_SOURCE);
		resize(window, width, height);
	}

	bool isValid() const {
		return fadeShader && fadeShader->isValid() && accumulation && accumulation->isValid() && previous
				&& previous->isValid();
	}

	/**
	 * @brief Reallocates both targets at a new size, dropping whatever trail they held -- the same
	 * "reset to black" the original's `windowResized` gets from calling `background(0)` again.
	 */
	void resize(gl2d::RenderWindow& window, uint32_t width, uint32_t height) {
		if (width == 0 || height == 0) {
			return;
		}

		accumulation = std::make_unique<gl2d::RenderTexture>(width, height);
		previous = std::make_unique<gl2d::RenderTexture>(width, height);

		if (!isValid()) {
			return;
		}

		/* Transparent: the fade pass multiplies whatever is here, so an empty trail must start at
		 * black rather than whatever uninitialized texels a fresh framebuffer holds. */
		window.clear(*accumulation, gl2d::Color(0, 0, 0, 0));
		window.clear(*previous, gl2d::Color(0, 0, 0, 0));
		window.setRenderTarget();
	}

	/**
	 * @brief Lays a dimmed copy of the previous frame into the accumulation target and leaves it
	 * active, ready for the new frame's points to be drawn on top of it.
	 */
	void beginScene(gl2d::RenderWindow& window, float dt) {
		if (!isValid()) {
			return;
		}

		window.setRenderTarget(*accumulation);

		/* Exponential decay expressed as a time constant, so the trail's length on screen stays the
		 * same whatever the frame rate; the floor is scaled the same way so its shape doesn't change
		 * with it either. */
		fadeShader->bind();
		fadeShader->setFloat("u_Fade", std::exp(-dt / FADE_SECONDS));
		fadeShader->setFloat("u_Floor", (1.0f / 255.0f) * std::min(dt * 60.0f, 4.0f));

		quad.setTexture(previous->getTexture());
		quad.setPosition(gl2d::Vec2(0.0f, 0.0f));

		/* NONE, not ALPHA: this pass *is* the target's new contents, dimmed -- it replaces them
		 * rather than blending with whatever else might be there. */
		window.draw(quad, gl2d::RenderStates(fadeShader, gl2d::BlendMode::NONE));
	}

	/**
	 * @brief Blits the accumulated image onto the window and makes the frame just drawn the one the
	 * next `beginScene` fades.
	 */
	void present(gl2d::RenderWindow& window) {
		if (!isValid()) {
			return;
		}

		window.setRenderTarget();

		quad.setTexture(accumulation->getTexture());
		quad.setPosition(gl2d::Vec2(0.0f, 0.0f));
		window.draw(quad, gl2d::RenderStates(gl2d::BlendMode::NONE));

		accumulation.swap(previous);
	}

private:
	static constexpr float FADE_SECONDS = 0.12f;

	std::unique_ptr<gl2d::RenderTexture> accumulation;
	std::unique_ptr<gl2d::RenderTexture> previous;
	std::shared_ptr<gl2d::Shader> fadeShader;
	gl2d::Sprite quad;
};

/**
 * @brief The point cloud itself: one evolving `counter` drives every point's position, exactly as
 * in the original sketch, drawn as quads stamped with `makeDotTexture` (`RenderWindow` has no
 * per-vertex point size, so a batched `PrimitiveArray` of `Points` couldn't reproduce the varying
 * dot size the lighting relies on).
 *
 * Each point goes straight through `RenderWindow::drawQuad` -- the same low-level call
 * `Sprite::draw` itself makes -- rather than through a reused `Sprite`/`Transformable`. At this
 * point count (tens of thousands per frame) that matters: `Transformable::getTransform` rebuilds
 * `translate * rotate * scale * translate` from scratch every time position changes (three full 4x4
 * products plus a `rotateZ` call, even though these points never rotate), the same cost `Text`/
 * `SdfText` avoid per glyph by building their transform with `Mat4::translatedBy` instead -- see the
 * note on it in Math.hpp. `drawPoint` below does the same: one cheap `translatedBy` folds in the
 * texture's center-origin, and the result is placed with a single translate/scale product instead of
 * a three-matrix chain.
 */
class PlanetField {
public:
	PlanetField() : dotTexture(makeDotTexture()) {
	}

	void update(float dt) {
		counter += COUNTER_SPEED * dt;
	}

	void draw(gl2d::RenderWindow& window, const gl2d::Vec2& center) {
		/* Planet first (even indices), ring on top (odd indices) -- draw order is stacking order
		 * with no depth test, so this is what makes the ring visually sit in front of the planet. */
		for (uint32_t i = PLANET_POINT_COUNT; i >= 2; i -= 2) {
			drawPoint(window, i, false, center);
		}
		for (uint32_t i = RING_POINT_COUNT; i > 1; i -= 2) {
			drawPoint(window, i, true, center);
		}
	}

private:
	void drawPoint(gl2d::RenderWindow& window, uint32_t i, bool isRing, const gl2d::Vec2& center) {
		double index = static_cast<double>(i);
		double c = static_cast<double>(counter);

		/* Original distance/angle logic, kept unchanged -- see the file comment. */
		double r = c / std::cos(c / index) + (isRing ? (c / 2.0 + std::fmod(index, c)) : 0.0);
		double a = c / 9.0 + index * index;

		double ringFlatten = isRing ? 0.28 : 1.0;
		double ringTilt = isRing ? 2.1 : 1.0;

		double x = r * std::sin(a) * std::cos((isRing ? 0.0 : index) / c);
		double y = r * std::cos(a + (isRing ? 2.0 : 0.0)) * ringFlatten * ringTilt;

		double size = 1.0 - std::cos(a);
		if (isRing) {
			double depth = std::sin(a + 2.0);
			/* map(depth, -1, 1, 0.4, 1.3) */
			size *= 0.4 + (depth + 1.0) / 2.0 * (1.3 - 0.4);
		}

		gl2d::Color color = isRing ? gl2d::Color(200, 220, 255, 160) : gl2d::Color(220, 200, 170, 180);

		/* diameter, not radius: the quad's unscaled local size is the whole DOT_TEXTURE_SIZE square,
		 * matching CircleShape's old (0,0)-(2*radius, 2*radius) box so the point's on-screen size is
		 * unchanged. */
		float diameter = static_cast<float>(size);
		float scale = diameter / static_cast<float>(DOT_TEXTURE_SIZE);

		gl2d::Vec2 position = center + gl2d::Vec2(static_cast<float>(x), static_cast<float>(y));
		constexpr float half = static_cast<float>(DOT_TEXTURE_SIZE) / 2.0f;

		/* Equivalent to Transformable's translate(position) * scale(scale) * translate(-origin), built
		 * without its rotate step (always identity here) and its three-matrix chain: translatedBy folds
		 * the origin offset into the scale matrix for six multiplications, leaving one ordinary product
		 * to place the result at `position`. */
		gl2d::Mat4 scaledAroundOrigin = gl2d::Mat4::translatedBy(
				gl2d::Mat4::scale(gl2d::Vec3(scale, scale, 1.0f)), gl2d::Vec2(-half, -half));
		gl2d::Mat4 transform = gl2d::Mat4::translate(gl2d::Vec3(position, 0.0f)) * scaledAroundOrigin;

		window.drawQuad(transform, gl2d::Vec2(static_cast<float>(DOT_TEXTURE_SIZE), static_cast<float>(DOT_TEXTURE_SIZE)),
				color, dotTexture, nullptr, gl2d::BlendMode::ALPHA);
	}

	float counter = 100.0f;
	std::shared_ptr<gl2d::Texture2D> dotTexture;
};

} /* namespace */

int main() {
	gl2d::WindowProps windowProps("gl2d planet", 1280, 720);
	gl2d::RenderWindow window(windowProps);
	window.setVSync(false);
	window.setFramerateLimit(60);

	TrailLayer trail(window, static_cast<uint32_t>(window.getWidth()), static_cast<uint32_t>(window.getHeight()));
	PlanetField planet;

	gl2d::Vec2 center(static_cast<float>(window.getWidth()) / 2.0f, static_cast<float>(window.getHeight()) / 2.0f);

	gl2d::Clock frameClock;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				}
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				trail.resize(window, static_cast<uint32_t>(resized->width), static_cast<uint32_t>(resized->height));
				center = gl2d::Vec2(static_cast<float>(resized->width) / 2.0f, static_cast<float>(resized->height) / 2.0f);
			}
		}

		float dt = frameClock.restart().asSeconds();

		planet.update(dt);

		window.clear(gl2d::Color::BLACK);

		trail.beginScene(window, dt);
		planet.draw(window, center);
		trail.present(window);

		window.display();
	}

	return 0;
}
