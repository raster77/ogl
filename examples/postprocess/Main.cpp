#include "gl2d/Gl2d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/*
 * Demonstrates gl2d::PostProcessChain: a scene is drawn once into the chain's scene target, run
 * through zero or more toggleable full-screen passes, then blitted into the window. Every pass here
 * is a plain gl2d::ShaderEffect ("one shader, one pass") except the neon glow, which is a
 * gl2d::BloomEffect (a real multi-pass PostProcessEffect) added to the chain as a single object.
 * Color grading and palette swap each read a small LUT texture built procedurally below (via
 * Texture2D::setData) rather than loaded from a file -- the only real cost of either effect is
 * building that LUT, not any engine code (see ShaderEffect::setInput).
 *
 * Controls:
 *   1   grayscale
 *   2   vignette (edge darkening only -- see 9 for the scanlines that used to live here)
 *   3   chromatic aberration (constant RGB offset)
 *   4   neon glow (BloomEffect: bright-pass, separable blur, additive composite)
 *   5   pixelation
 *   6   posterization
 *   7   ordered dithering (4x4 Bayer)
 *   8   film grain
 *   9   CRT: barrel curvature + scanlines
 *   0   distortion (heat-haze)
 *   G   color separation / glitch (intermittent scanline-band RGB split)
 *   L   color grading (per-channel tone-curve LUT)
 *   P   palette swap (luminance-indexed retro palette LUT)
 *   C   hold to bypass the chain and compare against the unprocessed scene
 *   H   toggle this help overlay
 *   F11 toggle fullscreen
 *   Escape   quit
 *
 * Fixed pipeline order regardless of which are on (see rebuildChain): glow first (its bright-pass
 * needs the scene's raw, undistorted colors), then color/tone effects, then quantization/pixelation,
 * then geometric glitches, then the screen-presentation layer (vignette, CRT, grain) last.
 */

enum EffectIndex : std::size_t {
	EFFECT_GRAYSCALE,
	EFFECT_VIGNETTE,
	EFFECT_CHROMATIC_ABERRATION,
	EFFECT_BLOOM,
	EFFECT_PIXELATION,
	EFFECT_POSTERIZATION,
	EFFECT_DITHERING,
	EFFECT_FILM_GRAIN,
	EFFECT_CRT,
	EFFECT_DISTORTION,
	EFFECT_GLITCH,
	EFFECT_COLOR_GRADING,
	EFFECT_PALETTE_SWAP,
	EFFECT_COUNT
};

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

/* Pure edge darkening now -- the scanlines that used to live here moved to CRT_FRAGMENT_SOURCE below,
 * alongside the barrel curvature they belong with. Radially symmetric in v_TexCoord.y, so it is
 * unaffected by the pass-vs-file v_TexCoord.y convention documented on ShaderEffect -- see
 * CHROMATIC_ABERRATION_FRAGMENT_SOURCE below for one that isn't. */
static const char* VIGNETTE_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;

void main()
{
	vec4 sceneColor = texture(u_Texture, v_TexCoord) * v_Color;

	vec2 fromCenter = v_TexCoord - vec2(0.5);
	float vignette = smoothstep(0.75, 0.25, length(fromCenter));

	o_Color = vec4(sceneColor.rgb * vignette, sceneColor.a);
}
)";

/* Offsets purely along X, so it stays correct either way v_TexCoord.y is oriented -- and it is the
 * one pass here that reads u_TexelSize, to exercise that part of the ShaderEffect contract. A
 * constant offset, unlike GLITCH_FRAGMENT_SOURCE below, which jitters it per band and per moment. */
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

/* u_PixelSize is a block edge length in texels (not UV units), so u_TexelSize * u_PixelSize gives the
 * block size in UV space directly -- resolution-independent, unlike a fixed UV-space grid that would
 * change apparent block count with the chain's size. */
static const char* PIXELATION_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;
uniform float u_PixelSize;

void main()
{
	vec2 block = u_TexelSize * u_PixelSize;
	vec2 uv = (floor(v_TexCoord / block) + 0.5) * block;
	o_Color = texture(u_Texture, uv) * v_Color;
}
)";

static const char* POSTERIZATION_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Levels;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	vec3 quantized = floor(color.rgb * u_Levels) / u_Levels;
	o_Color = vec4(quantized, color.a);
}
)";

/* Ordered (Bayer) dithering: rather than quantizing every pixel to the same nearest level
 * (POSTERIZATION_FRAGMENT_SOURCE's hard bands), each pixel rounds up or down against a fixed 4x4
 * threshold tied to its position in the destination framebuffer (gl_FragCoord, not v_TexCoord --
 * the pattern must stay pixel-locked to the screen, not stretch with UV space), so the *average* over
 * a 4x4 block approximates the true intensity between two quantization levels. */
static const char* DITHERING_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Levels;

const float BAYER[16] = float[16](
	 0.0,  8.0,  2.0, 10.0,
	12.0,  4.0, 14.0,  6.0,
	 3.0, 11.0,  1.0,  9.0,
	15.0,  7.0, 13.0,  5.0
);

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;

	ivec2 p = ivec2(mod(gl_FragCoord.xy, 4.0));
	float threshold = (BAYER[p.y * 4 + p.x] + 0.5) / 16.0;

	vec3 scaled = color.rgb * u_Levels;
	vec3 quantized = (floor(scaled) + step(threshold, fract(scaled))) / u_Levels;

	o_Color = vec4(quantized, color.a);
}
)";

/* Cheap per-pixel pseudo-random noise (a sine-hash, not a texture lookup) offset by u_Time so the
 * grain resamples every frame instead of sitting still like a printed texture would. */
static const char* FILM_GRAIN_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Time;
uniform float u_Intensity;

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453123);
}

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float noise = hash(gl_FragCoord.xy + u_Time * 137.0) - 0.5;
	o_Color = vec4(color.rgb + noise * u_Intensity, color.a);
}
)";

/* Barrel-distorts v_TexCoord around the screen center before sampling, then applies scanlines to the
 * result -- the CRT-tube half of what VIGNETTE_FRAGMENT_SOURCE used to also do before the scanline
 * term moved here to sit next to the curvature it's meant to accompany. A texel the curvature pushes
 * outside [0, 1] is written black rather than left unsampled: every pass must overwrite its whole
 * destination (BlendMode::NONE, see CLAUDE.md/ShaderEffect) -- skipping those texels via `discard`
 * would leave a stale, up-to-two-frames-old ping-pong result showing through at the rounded corners. */
static const char* CRT_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform float u_Time;
uniform float u_Curvature;

void main()
{
	vec2 centered = v_TexCoord * 2.0 - 1.0;
	centered *= 1.0 + u_Curvature * dot(centered, centered);
	vec2 uv = centered * 0.5 + 0.5;

	if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
		o_Color = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}

	vec4 color = texture(u_Texture, uv);
	float scanline = 0.85 + 0.15 * sin(uv.y * 400.0 - u_Time * 6.0);
	o_Color = vec4(color.rgb * scanline, color.a) * v_Color;
}
)";

/* Heat-haze / water: samples through a per-pixel sinusoidal offset that shifts with u_Time, each axis
 * driven by the *other* coordinate so the ripple isn't a uniform screen-wide wave. */
static const char* DISTORTION_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;
uniform float u_Time;

void main()
{
	vec2 offset = vec2(
		sin(v_TexCoord.y * 40.0 + u_Time * 3.0),
		sin(v_TexCoord.x * 40.0 + u_Time * 2.0)
	) * u_TexelSize * 6.0;

	o_Color = texture(u_Texture, v_TexCoord + offset) * v_Color;
}
)";

/* Color separation / glitch: like CHROMATIC_ABERRATION_FRAGMENT_SOURCE's RGB split, but the whole
 * sample point jitters horizontally, and only within an intermittently "corrupted" horizontal band --
 * both driven by a per-band, per-time-step hash rather than a smooth function of v_TexCoord, so the
 * effect reads as digital corruption rather than a steady lens artifact. */
static const char* GLITCH_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform vec2 u_TexelSize;
uniform float u_Time;

float hash(float n)
{
	return fract(sin(n) * 43758.5453123);
}

void main()
{
	float band = floor(v_TexCoord.y * 40.0);
	float step_ = floor(u_Time * 8.0);

	float active = step(0.85, hash(band * 7.31 + step_));
	float jitter = (hash(band * 13.17 + step_) - 0.5) * 0.06 * active;

	vec2 uv = vec2(v_TexCoord.x + jitter, v_TexCoord.y);
	vec2 split = u_TexelSize * 4.0;

	float r = texture(u_Texture, uv + vec2(split.x, 0.0)).r;
	float g = texture(u_Texture, uv).g;
	float b = texture(u_Texture, uv - vec2(split.x, 0.0)).b;
	float a = texture(u_Texture, uv).a;

	o_Color = vec4(r, g, b, a) * v_Color;
}
)";

/* Per-channel tone-curve LUT: u_Lut is a 256x1 texture where, at UV.x = t, (r, g, b) holds this
 * effect's independent red/green/blue response curves at input intensity t -- a real color grade
 * (each channel graded on its own), as opposed to PALETTE_SWAP_FRAGMENT_SOURCE's single shared
 * luminance-to-color mapping below. Sampling each output channel from the *same* input channel's
 * value is what keeps the three curves independent instead of cross-mixing. */
static const char* COLOR_GRADING_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Lut;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float r = texture(u_Lut, vec2(color.r, 0.5)).r;
	float g = texture(u_Lut, vec2(color.g, 0.5)).g;
	float b = texture(u_Lut, vec2(color.b, 0.5)).b;
	o_Color = vec4(r, g, b, color.a);
}
)";

/* Palette swapping: the original color only ever feeds a single luminance value, which then looks up
 * one color from a small retro gradient -- see COLOR_GRADING_FRAGMENT_SOURCE above for the contrasting
 * per-channel technique. u_Palette is built with only 8 texels and left smooth-filtered (see
 * buildPaletteLut below), so GL_LINEAR does the interpolation between stops for free. */
static const char* PALETTE_SWAP_FRAGMENT_SOURCE = R"(
#version 330 core

layout(location = 0) out vec4 o_Color;

in vec4 v_Color;
in vec2 v_TexCoord;

uniform sampler2D u_Texture;
uniform sampler2D u_Palette;

void main()
{
	vec4 color = texture(u_Texture, v_TexCoord) * v_Color;
	float luma = dot(color.rgb, vec3(0.299, 0.587, 0.114));
	vec3 palette = texture(u_Palette, vec2(luma, 0.5)).rgb;
	o_Color = vec4(palette, color.a);
}
)";

static const char* HELP_FONT_PATH = "assets/Roboto-Regular.ttf";

/* Listed in the same fixed pipeline order as rebuildChain below, not keyboard order, so the overlay
 * doubles as a map of what runs before what. */
static const char* HELP_TEXT =
	"Controls\n"
	"\n"
	"4  Neon glow (bloom)\n"
	"0  Distortion (heat-haze)\n"
	"L  Color grading\n"
	"P  Palette swap\n"
	"1  Grayscale\n"
	"6  Posterization\n"
	"7  Dithering\n"
	"5  Pixelation\n"
	"G  Glitch\n"
	"3  Chromatic aberration\n"
	"2  Vignette\n"
	"9  CRT\n"
	"8  Film grain\n"
	"\n"
	"C  Hold: bypass chain (compare)\n"
	"H  Toggle this help\n"
	"F11  Toggle fullscreen\n"
	"Escape  Quit";

static unsigned char toByte(float normalized) {
	return static_cast<unsigned char>(std::clamp(normalized, 0.0f, 1.0f) * 255.0f);
}

/* 256x1 RGBA texture: at texel x, (r, g, b) holds this grade's red/green/blue response to input
 * intensity x/255 -- lifted, roughly unchanged, and slightly crushed/cooled respectively, a cheap
 * approximation of a teal-shadow/warm-highlight cinematic grade. Built procedurally (Texture2D::setData)
 * rather than loaded from a file, since the curve is simple enough to compute directly -- a real
 * asset-based grade would instead load a baked LUT image the same way Font loads a font file. */
static std::shared_ptr<gl2d::Texture2D> buildColorGradingLut() {
	std::vector<unsigned char> pixels(256 * 4);
	for (int x = 0; x < 256; ++x) {
		float t = static_cast<float>(x) / 255.0f;
		pixels[x * 4 + 0] = toByte(std::pow(t, 0.85f));
		pixels[x * 4 + 1] = toByte(t);
		pixels[x * 4 + 2] = toByte(std::pow(t, 1.15f) * 0.9f);
		pixels[x * 4 + 3] = 255;
	}

	auto lut = std::make_shared<gl2d::Texture2D>(256, 1);
	lut->setSmooth(true);
	lut->setData(pixels.data(), pixels.size());
	return lut;
}

/* 8x1 RGBA texture, a dark-navy-to-warm-cream retro gradient. Deliberately only 8 texels: sampled
 * with GL_LINEAR (Texture2D's default) and CLAMP_TO_EDGE, the hardware interpolates between stops on
 * its own, which is what PALETTE_SWAP_FRAGMENT_SOURCE relies on instead of building a smooth 256-entry
 * ramp by hand. */
static std::shared_ptr<gl2d::Texture2D> buildPaletteLut() {
	static const unsigned char STOPS[8][3] = {
		{ 10, 10, 30 }, { 40, 20, 70 }, { 90, 30, 90 }, { 160, 50, 90 },
		{ 220, 90, 70 }, { 250, 150, 80 }, { 255, 210, 120 }, { 255, 250, 220 },
	};

	std::vector<unsigned char> pixels(8 * 4);
	for (int x = 0; x < 8; ++x) {
		pixels[x * 4 + 0] = STOPS[x][0];
		pixels[x * 4 + 1] = STOPS[x][1];
		pixels[x * 4 + 2] = STOPS[x][2];
		pixels[x * 4 + 3] = 255;
	}

	auto lut = std::make_shared<gl2d::Texture2D>(8, 1);
	lut->setSmooth(true);
	lut->setData(pixels.data(), pixels.size());
	return lut;
}

int main() {
	gl2d::WindowProps windowProps("gl2d post-processing", 1280, 720);
	gl2d::RenderWindow window(windowProps);

	gl2d::PostProcessChain chain(window, static_cast<uint32_t>(window.getWidth()),
			static_cast<uint32_t>(window.getHeight()));

	auto fxGrayscale = std::make_shared<gl2d::ShaderEffect>(GRAYSCALE_FRAGMENT_SOURCE);
	auto fxVignette = std::make_shared<gl2d::ShaderEffect>(VIGNETTE_FRAGMENT_SOURCE);
	auto fxChromaticAberration = std::make_shared<gl2d::ShaderEffect>(CHROMATIC_ABERRATION_FRAGMENT_SOURCE);
	auto fxBloom = std::make_shared<gl2d::BloomEffect>();

	auto fxPixelation = std::make_shared<gl2d::ShaderEffect>(PIXELATION_FRAGMENT_SOURCE);
	fxPixelation->getShader()->setFloat("u_PixelSize", 6.0f);

	auto fxPosterization = std::make_shared<gl2d::ShaderEffect>(POSTERIZATION_FRAGMENT_SOURCE);
	fxPosterization->getShader()->setFloat("u_Levels", 6.0f);

	auto fxDithering = std::make_shared<gl2d::ShaderEffect>(DITHERING_FRAGMENT_SOURCE);
	fxDithering->getShader()->setFloat("u_Levels", 4.0f);

	auto fxFilmGrain = std::make_shared<gl2d::ShaderEffect>(FILM_GRAIN_FRAGMENT_SOURCE);
	fxFilmGrain->getShader()->setFloat("u_Intensity", 0.08f);

	auto fxCrt = std::make_shared<gl2d::ShaderEffect>(CRT_FRAGMENT_SOURCE);
	fxCrt->getShader()->setFloat("u_Curvature", 0.15f);

	auto fxDistortion = std::make_shared<gl2d::ShaderEffect>(DISTORTION_FRAGMENT_SOURCE);
	auto fxGlitch = std::make_shared<gl2d::ShaderEffect>(GLITCH_FRAGMENT_SOURCE);

	auto fxColorGrading = std::make_shared<gl2d::ShaderEffect>(COLOR_GRADING_FRAGMENT_SOURCE);
	fxColorGrading->setInput("u_Lut", buildColorGradingLut());

	auto fxPaletteSwap = std::make_shared<gl2d::ShaderEffect>(PALETTE_SWAP_FRAGMENT_SOURCE);
	fxPaletteSwap->setInput("u_Palette", buildPaletteLut());

	std::array<bool, EFFECT_COUNT> enabled = {};
	enabled[EFFECT_VIGNETTE] = true;
	enabled[EFFECT_BLOOM] = true;

	/* Individual effects can't be toggled in place -- addEffect only appends -- so a toggle rebuilds
	 * the chain from scratch in its fixed order every time. See this file's header comment for why
	 * this particular order. */
	auto rebuildChain = [&]() {
		chain.clearEffects();
		if (enabled[EFFECT_BLOOM]) {
			chain.addEffect(fxBloom);
		}
		if (enabled[EFFECT_DISTORTION]) {
			chain.addEffect(fxDistortion);
		}
		if (enabled[EFFECT_COLOR_GRADING]) {
			chain.addEffect(fxColorGrading);
		}
		if (enabled[EFFECT_PALETTE_SWAP]) {
			chain.addEffect(fxPaletteSwap);
		}
		if (enabled[EFFECT_GRAYSCALE]) {
			chain.addEffect(fxGrayscale);
		}
		if (enabled[EFFECT_POSTERIZATION]) {
			chain.addEffect(fxPosterization);
		}
		if (enabled[EFFECT_DITHERING]) {
			chain.addEffect(fxDithering);
		}
		if (enabled[EFFECT_PIXELATION]) {
			chain.addEffect(fxPixelation);
		}
		if (enabled[EFFECT_GLITCH]) {
			chain.addEffect(fxGlitch);
		}
		if (enabled[EFFECT_CHROMATIC_ABERRATION]) {
			chain.addEffect(fxChromaticAberration);
		}
		if (enabled[EFFECT_VIGNETTE]) {
			chain.addEffect(fxVignette);
		}
		if (enabled[EFFECT_CRT]) {
			chain.addEffect(fxCrt);
		}
		if (enabled[EFFECT_FILM_GRAIN]) {
			chain.addEffect(fxFilmGrain);
		}
	};
	rebuildChain();

	auto toggle = [&](std::size_t index) {
		enabled[index] = !enabled[index];
		rebuildChain();
	};

	gl2d::Vec2 windowSize(static_cast<float>(window.getWidth()), static_cast<float>(window.getHeight()));
	gl2d::Vec2 center = windowSize * 0.5f;

	gl2d::RectangleShape square(gl2d::Vec2(140.0f, 140.0f));
	square.setOrigin(gl2d::Vec2(70.0f, 70.0f));
	square.setPosition(center);
	square.setColor(gl2d::Color(230, 90, 60));

	gl2d::CircleShape orbiter(40.0f);
	orbiter.setOrigin(gl2d::Vec2(40.0f, 40.0f));
	orbiter.setColor(gl2d::Color(80, 200, 230));

	/* The help overlay is drawn straight onto the window, never through the chain -- it's UI, not
	 * scene content, and should stay readable regardless of which effects are on. */
	auto helpFont = std::make_shared<gl2d::Font>(HELP_FONT_PATH);

	gl2d::RectangleShape helpBackdrop(windowSize);
	helpBackdrop.setColor(gl2d::Color(30, 30, 30, 200));

	gl2d::Text helpText(helpFont, HELP_TEXT, 22.0f);
	helpText.setPosition(gl2d::Vec2(40.0f, 30.0f));
	helpText.setColor(gl2d::Color::WHITE);

	bool helpVisible = false;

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
					helpBackdrop.setSize(windowSize);

					/* The window's own active view doesn't auto-follow a resize by design (see
					 * RenderWindow::setView) -- chain.display() saves/restores it around its own blit,
					 * so it stays whatever it was, but square/orbiter (compareBypass path) and the help
					 * overlay are drawn straight onto the window, not through the chain, so without this
					 * they'd stay pinned to the pre-resize 1280x720 view once fullscreen changes the
					 * framebuffer size, the same way the FPS text did in examples/sandbox. */
					window.setView(window.getDefaultView());
				}
			} else if (const auto* key = event->getIf<gl2d::Event::KeyPressed>()) {
				if (key->code == gl2d::Keyboard::Key::Escape) {
					window.close();
				} else if (key->code == gl2d::Keyboard::Key::F11) {
					window.toggleFullscreen();
				} else if (key->code == gl2d::Keyboard::Key::Num1) {
					toggle(EFFECT_GRAYSCALE);
				} else if (key->code == gl2d::Keyboard::Key::Num2) {
					toggle(EFFECT_VIGNETTE);
				} else if (key->code == gl2d::Keyboard::Key::Num3) {
					toggle(EFFECT_CHROMATIC_ABERRATION);
				} else if (key->code == gl2d::Keyboard::Key::Num4) {
					toggle(EFFECT_BLOOM);
				} else if (key->code == gl2d::Keyboard::Key::Num5) {
					toggle(EFFECT_PIXELATION);
				} else if (key->code == gl2d::Keyboard::Key::Num6) {
					toggle(EFFECT_POSTERIZATION);
				} else if (key->code == gl2d::Keyboard::Key::Num7) {
					toggle(EFFECT_DITHERING);
				} else if (key->code == gl2d::Keyboard::Key::Num8) {
					toggle(EFFECT_FILM_GRAIN);
				} else if (key->code == gl2d::Keyboard::Key::Num9) {
					toggle(EFFECT_CRT);
				} else if (key->code == gl2d::Keyboard::Key::Num0) {
					toggle(EFFECT_DISTORTION);
				} else if (key->code == gl2d::Keyboard::Key::G) {
					toggle(EFFECT_GLITCH);
				} else if (key->code == gl2d::Keyboard::Key::L) {
					toggle(EFFECT_COLOR_GRADING);
				} else if (key->code == gl2d::Keyboard::Key::P) {
					toggle(EFFECT_PALETTE_SWAP);
				} else if (key->code == gl2d::Keyboard::Key::C) {
					compareBypass = true;
				} else if (key->code == gl2d::Keyboard::Key::H) {
					helpVisible = !helpVisible;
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

		/* Each setFloat binds its shader's program, so these are only paid for while the matching
		 * effect is actually in the chain. */
		if (enabled[EFFECT_FILM_GRAIN]) {
			fxFilmGrain->getShader()->setFloat("u_Time", time);
		}
		if (enabled[EFFECT_CRT]) {
			fxCrt->getShader()->setFloat("u_Time", time);
		}
		if (enabled[EFFECT_DISTORTION]) {
			fxDistortion->getShader()->setFloat("u_Time", time);
		}
		if (enabled[EFFECT_GLITCH]) {
			fxGlitch->getShader()->setFloat("u_Time", time);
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

		if (helpVisible) {
			window.draw(helpBackdrop);
			window.draw(helpText);
		}

		window.display();
	}

	return 0;
}
