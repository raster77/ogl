#include "gl2d/Gl2d.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>

/*
 * Demonstrates gl2d::PostProcessChain: a scene is drawn once into the chain's scene target, run
 * through zero or more toggleable full-screen passes, then blitted into the window. Most passes here
 * are a plain ShaderEffect ("one shader, one pass"); the neon glow is the one exception -- it needs
 * four (bright-pass, separable blur X, separable blur Y, then an additive composite reading the
 * untouched scene), which is exactly what a hand-rolled multi-pass PostProcessEffect (a real
 * BlurEffect/BloomEffect) would also do internally -- see post-processing.md, section
 * "Étapes suivantes".
 *
 * Controls:
 *   1 / 2 / 3   toggle grayscale / vignette+scanlines / chromatic aberration
 *   4           toggle the neon glow (bloom): bright-pass, separable blur, additive composite
 *   C           hold to bypass the chain and compare against the unprocessed scene
 *   Escape      quit
 *
 * Fixed pipeline order regardless of which are on: neon glow, then grayscale, then vignette, then
 * chromatic aberration -- the glow reads the raw scene colors (via setSceneInput) before anything
 * else desaturates or distorts them, and the vignette/scanlines are meant to sit on top of everything.
 */

static const char* GRAYSCALE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float luma = dot(color.rgb, vec3(0.299, 0.587, 0.114));
	o_Color = vec4(vec3(luma), color.a);
}
)";

/* Symmetric in v_TexCoord.y, so it is unaffected by the pass-vs-file v_TexCoord.y convention
 * documented on ShaderEffect -- see CHROMATIC_ABERRATION_FRAGMENT_SOURCE below for one that isn't. */
static const char* VIGNETTE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Time;

void main()
{
	vec4 sceneColor = texture(u_Texture, v_TexCoord) * v_Color;

	vec2 fromCenter = v_TexCoord - vec2(0.5);
	float vignette = smoothstep(0.75, 0.25, length(fromCenter));
	float scanline = 0.9 + 0.1 * sin(v_TexCoord.y * 400.0 - u_Time * 6.0);

	o_Color = vec4(sceneColor.rgb * vignette * scanline, sceneColor.a);
}
)";

/* Offsets purely along X, so it stays correct either way v_TexCoord.y is oriented -- and it is the
 * one pass here that reads u_TexelSize, to exercise that part of the ShaderEffect contract. */
static const char* CHROMATIC_ABERRATION_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;

void main()
{
	vec2 offset = vec2(u_TexelSize.x * 3.0, 0.0);

	float r = texture(u_Texture, v_TexCoord + offset).r;
	float g = texture(u_Texture, v_TexCoord).g;
	float b = texture(u_Texture, v_TexCoord - offset).b;
	float a = texture(u_Texture, v_TexCoord).a;

	o_Color = vec4(r, g, b, a) * v_Color;
}
)";

/*
 * Neon glow, pass 1: bright-pass only, no blur yet -- keeps only the already-bright/saturated pixels,
 * so the dark background doesn't wash out gray once blurred. The LDR (RGBA8) threshold-on-luminance
 * approach post-processing.md documents as the trade-off against a true HDR bloom.
 */
static const char* NEON_BRIGHT_PASS_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float brightness = max(max(color.r, color.g), color.b);
	float mask = smoothstep(0.35, 0.75, brightness);
	o_Color = vec4(color.rgb * mask, 1.0);
}
)";

/*
 * Neon glow, passes 2 and 3: a separable blur -- one horizontal pass, one vertical -- rather than the
 * 2D kernel a single combined pass would need for the same radius. 17 taps spaced 3 texels apart per
 * axis reach roughly 24 texels either side, wide enough for the glow to visibly bleed past a shape's
 * silhouette into the background -- a handful of taps at a 1-texel spacing (as a naive first cut
 * looks like) stays imperceptibly thin at any real window size. Reads u_TexelSize (see ShaderEffect's
 * contract) so the tap spacing follows the source's own resolution rather than a fixed pixel offset.
 */
static const char* NEON_BLUR_HORIZONTAL_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;

void main()
{
	vec3 sum = vec3(0.0);
	float totalWeight = 0.0;

	for (int i = -8; i <= 8; ++i) {
		float weight = 1.0 / (1.0 + float(i * i) * 0.15);
		vec2 offset = vec2(u_TexelSize.x * float(i) * 3.0, 0.0);
		sum += texture(u_Texture, v_TexCoord + offset).rgb * weight;
		totalWeight += weight;
	}

	o_Color = vec4(sum / totalWeight, 1.0) * v_Color;
}
)";

static const char* NEON_BLUR_VERTICAL_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;

void main()
{
	vec3 sum = vec3(0.0);
	float totalWeight = 0.0;

	for (int i = -8; i <= 8; ++i) {
		float weight = 1.0 / (1.0 + float(i * i) * 0.15);
		vec2 offset = vec2(0.0, u_TexelSize.y * float(i) * 3.0);
		sum += texture(u_Texture, v_TexCoord + offset).rgb * weight;
		totalWeight += weight;
	}

	o_Color = vec4(sum / totalWeight, 1.0) * v_Color;
}
)";

/*
 * Neon glow, pass 4: additively composites the blurred glow (u_Texture, this pass's source -- the
 * vertical blur's output) back onto the untouched scene (u_Scene, bound via setSceneInput).
 * BlendMode::NONE still applies to the pass itself -- the addition happens by hand in the shader,
 * not through GL blending, which is what lets a single overwrite-style pass do it.
 */
static const char* NEON_COMPOSITE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Scene;

void main()
{
	vec4 scene = texture(u_Scene, v_TexCoord);
	vec3 glow = texture(u_Texture, v_TexCoord).rgb;

	o_Color = vec4(scene.rgb + glow * 1.6, scene.a) * v_Color;
}
)";

int main() {
	gl2d::WindowProps windowProps("gl2d post-processing", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::PostProcessChain chain(window, static_cast<uint32_t>(window.getWidth()),
			static_cast<uint32_t>(window.getHeight()));

	auto grayscale = std::make_shared<gl2d::ShaderEffect>(GRAYSCALE_FRAGMENT_SOURCE);
	auto vignette = std::make_shared<gl2d::ShaderEffect>(VIGNETTE_FRAGMENT_SOURCE);
	auto chromaticAberration = std::make_shared<gl2d::ShaderEffect>(CHROMATIC_ABERRATION_FRAGMENT_SOURCE);

	auto neonBrightPass = std::make_shared<gl2d::ShaderEffect>(NEON_BRIGHT_PASS_FRAGMENT_SOURCE);
	auto neonBlurHorizontal = std::make_shared<gl2d::ShaderEffect>(NEON_BLUR_HORIZONTAL_FRAGMENT_SOURCE);
	auto neonBlurVertical = std::make_shared<gl2d::ShaderEffect>(NEON_BLUR_VERTICAL_FRAGMENT_SOURCE);
	auto neonComposite = std::make_shared<gl2d::ShaderEffect>(NEON_COMPOSITE_FRAGMENT_SOURCE);
	neonComposite->setSceneInput("u_Scene");

	/* grayscale, vignette, chromatic aberration, neon glow -- indices match keys 1/2/3/4 below. */
	std::array<bool, 4> enabled = { false, true, false, true };

	/* Individual effects can't be toggled in place -- addEffect only appends -- so a toggle rebuilds
	 * the chain from scratch in its fixed order every time. Neon glow is four passes (bright-pass,
	 * blur X, blur Y, composite) that always go in together, first, so they read the scene's raw
	 * colors before grayscale/vignette/chromatic aberration touch them. */
	auto rebuildChain = [&]() {
		chain.clearEffects();
		if (enabled[3]) {
			chain.addEffect(neonBrightPass);
			chain.addEffect(neonBlurHorizontal);
			chain.addEffect(neonBlurVertical);
			chain.addEffect(neonComposite);
		}
		if (enabled[0]) {
			chain.addEffect(grayscale);
		}
		if (enabled[1]) {
			chain.addEffect(vignette);
		}
		if (enabled[2]) {
			chain.addEffect(chromaticAberration);
		}
	};
	rebuildChain();

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	gl2d::RectangleShape square(gl2d::Vec2(140.0f, 140.0f));
	square.setOrigin(gl2d::Vec2(70.0f, 70.0f));
	square.setPosition(center);
	square.setColor(gl2d::Color(230, 90, 60));

	gl2d::CircleShape orbiter(40.0f);
	orbiter.setOrigin(gl2d::Vec2(40.0f, 40.0f));
	orbiter.setColor(gl2d::Color(80, 200, 230));

	gl2d::Clock appClock;
	bool compareBypass = false;

	while (!window.shouldClose()) {
		while (std::optional<gl2d::Event> event = window.pollEvent()) {
			if (event->is<gl2d::Event::Closed>()) {
				window.close();
			} else if (const auto* resized = event->getIf<gl2d::Event::Resized>()) {
				/* A minimized window reports 0x0 (see RenderWindow's own framebufferSizeCallback):
				 * resizing the chain to that fails every target's allocation and logs three "framebuffer
				 * incomplete" lines for nothing. Skip it and keep the chain at its last usable size. */
				if (resized->width > 0 && resized->height > 0) {
					chain.resize(static_cast<uint32_t>(resized->width), static_cast<uint32_t>(resized->height));
					windowSize = gl2d::Vec2(static_cast<float>(resized->width), static_cast<float>(resized->height));
					center = windowSize * 0.5f;
					square.setPosition(center);
				}
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::Num1) {
					enabled[0] = !enabled[0];
					rebuildChain();
				} else if (key->code == gl2d::Keyboard::Key::Num2) {
					enabled[1] = !enabled[1];
					rebuildChain();
				} else if (key->code == gl2d::Keyboard::Key::Num3) {
					enabled[2] = !enabled[2];
					rebuildChain();
				} else if (key->code == gl2d::Keyboard::Key::Num4) {
					enabled[3] = !enabled[3];
					rebuildChain();
				} else if (key->code == gl2d::Keyboard::Key::C) {
					compareBypass = true;
				}
			} else if (const auto* keyReleased = event->getIf<gl2d::Event::KeyReleased>()) {
				if (keyReleased->code == gl2d::Keyboard::Key::C) {
					compareBypass = false;
				}
			}
		}

		float time = appClock.getElapsedTime().asSeconds();
		square.setRotation(time * 20.0f);
		orbiter.setPosition(center + gl2d::Vec2(std::cos(time), std::sin(time)) * 220.0f);

		/* setFloat binds the shader's program, so this is one glUseProgram call per frame for an effect
		 * that may not even be in the chain -- gated on enabled[1] to make it free when it isn't. */
		if (enabled[1]) {
			vignette->getShader()->setFloat("u_Time", time);
		}

		if (compareBypass) {
			window.clear(gl2d::Color(20, 20, 28));
			window.draw(square);
			window.draw(orbiter);
		} else {
			chain.clear(gl2d::Color(20, 20, 28));
			window.draw(square);
			window.draw(orbiter);
			chain.display();
		}

		window.display();
	}

	return 0;
}
