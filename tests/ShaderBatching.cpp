#include "gl2d/Gl2d.hpp"
#include "gl2d/SdfFont.hpp"
#include "gl2d/SdfText.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

/* Written while applying section 2.1 of ../code-review.md ("SdfText emet un draw call par glyphe").
 * Covers the batching of custom-shader quads: that it happens at all, that it stops at every
 * boundary where one batch could no longer be one draw call (shader, texture, blend mode), and that
 * it never outlives the drawable::draw that submitted it -- which is what keeps a deferred draw call
 * from picking up uniforms set for the *next* drawable. */

static const int SIZE = 200;

static const char* BLUE_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = vec4(0.0, 0.0, 1.0, 1.0) * texture(u_Texture, v_TexCoord); }
)";

static const char* GREEN_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = vec4(0.0, 1.0, 0.0, 1.0) * texture(u_Texture, v_TexCoord); }
)";

static const char* TINT_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
uniform vec4 u_Tint;
void main() { o_Color = u_Tint * texture(u_Texture, v_TexCoord); }
)";

static int failures = 0;

static void check(const char* what, bool ok) {
	std::printf("  %-52s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/* glReadPixels' origin is bottom-left; gl2d's is top-left. */
static void readPixel(int x, int y, unsigned char* out) {
	glReadPixels(x, SIZE - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

static bool isNear(const unsigned char* p, int r, int g, int b) {
	return std::abs(p[0] - r) < 40 && std::abs(p[1] - g) < 40 && std::abs(p[2] - b) < 40;
}

static void expect(const char* what, int x, int y, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	readPixel(x, y, p);
	bool ok = isNear(p, r, g, b);
	std::printf("  %-52s %3d %3d %3d  (expected %3d %3d %3d)  %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/**
 * @brief Submits two custom-shader quads and samples the framebuffer in between, from inside its
 * own draw.
 *
 * The pixel it reads is the whole point: while the batch is still pending, the first quad must not
 * have reached the framebuffer yet.
 */
class ProbingDrawable : public gl2d::Drawable {
public:
	ProbingDrawable(const std::shared_ptr<gl2d::Shader>& shader) : shader(shader) {
	}

	mutable unsigned char probe[4] = {0, 0, 0, 0};

protected:
	void draw(gl2d::RenderWindow& target, const gl2d::RenderStates&) const override {
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(0.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, shader);
		glFinish();
		readPixel(25, 25, probe);
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(100.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, shader);
	}

private:
	std::shared_ptr<gl2d::Shader> shader;
};

/**
 * @brief Submits two quads through the same custom shader, each sampling its own texture.
 */
class TwoTextureDrawable : public gl2d::Drawable {
public:
	TwoTextureDrawable(const std::shared_ptr<gl2d::Shader>& shader,
			const std::shared_ptr<gl2d::Texture2D>& first, const std::shared_ptr<gl2d::Texture2D>& second) :
			shader(shader), first(first), second(second) {
	}

protected:
	void draw(gl2d::RenderWindow& target, const gl2d::RenderStates&) const override {
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(0.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, first, shader);
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(100.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, second, shader);
	}

private:
	std::shared_ptr<gl2d::Shader> shader;
	std::shared_ptr<gl2d::Texture2D> first;
	std::shared_ptr<gl2d::Texture2D> second;
};

/**
 * @brief Submits two quads through the same custom shader, with two different blend modes.
 */
class TwoBlendModeDrawable : public gl2d::Drawable {
public:
	TwoBlendModeDrawable(const std::shared_ptr<gl2d::Shader>& shader) : shader(shader) {
	}

protected:
	void draw(gl2d::RenderWindow& target, const gl2d::RenderStates&) const override {
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(0.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, shader, gl2d::BlendMode::ALPHA);
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(100.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, shader, gl2d::BlendMode::ADD);
	}

private:
	std::shared_ptr<gl2d::Shader> shader;
};

/**
 * @brief Submits two quads inside one draw, through two different custom shaders.
 */
class TwoShaderDrawable : public gl2d::Drawable {
public:
	TwoShaderDrawable(const std::shared_ptr<gl2d::Shader>& first, const std::shared_ptr<gl2d::Shader>& second) :
			first(first), second(second) {
	}

protected:
	void draw(gl2d::RenderWindow& target, const gl2d::RenderStates&) const override {
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(0.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, first);
		target.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(100.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
				gl2d::Color::WHITE, nullptr, second);
	}

private:
	std::shared_ptr<gl2d::Shader> first;
	std::shared_ptr<gl2d::Shader> second;
};

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("ShaderBatching", SIZE, SIZE));

	/* Window creation fails with no display (headless CI). 77 is CTest's "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	const char* vertexSource = gl2d::RenderWindow::getDefaultVertexSource();
	auto blueShader = std::make_shared<gl2d::Shader>(vertexSource, BLUE_FRAGMENT);
	auto greenShader = std::make_shared<gl2d::Shader>(vertexSource, GREEN_FRAGMENT);
	auto tintShader = std::make_shared<gl2d::Shader>(vertexSource, TINT_FRAGMENT);

	/* --- Custom-shader quads really are deferred into the batch --- */
	std::printf("Batching, observed from inside the drawable:\n");
	window.clear(gl2d::Color::BLACK);
	ProbingDrawable probing(blueShader);
	window.draw(probing);
	glFinish();

	check("first quad not drawn yet while the batch is pending", isNear(probing.probe, 0, 0, 0));
	expect("first quad drawn once draw() returns", 25, 25, 0, 0, 255);
	expect("second quad drawn too", 125, 25, 0, 0, 255);

	/* --- drawQuad called directly, outside any draw(), stays immediate: this is the path
	 * ShaderEffect uses, having bound its extra inputs on units 1+ just before. --- */
	std::printf("Direct drawQuad, outside any drawable:\n");
	window.clear(gl2d::Color::BLACK);
	window.drawQuad(gl2d::Mat4::translate(gl2d::Vec3(0.0f, 0.0f, 0.0f)), gl2d::Vec2(50.0f, 50.0f),
			gl2d::Color::WHITE, nullptr, blueShader);
	glFinish();

	expect("drawn before drawQuad returned, with no flush", 25, 25, 0, 0, 255);

	/* --- One batch is one draw call, so a second shader inside the same draw must end it --- */
	std::printf("Two custom shaders inside one draw:\n");
	window.clear(gl2d::Color::BLACK);
	TwoShaderDrawable twoShaders(blueShader, greenShader);
	window.draw(twoShaders);
	glFinish();

	expect("first quad keeps its own shader", 25, 25, 0, 0, 255);
	expect("second quad drawn with the second shader", 125, 25, 0, 255, 0);

	/* --- A custom-shader batch samples one texture, from unit 0 --- */
	std::printf("Two textures through one custom shader:\n");
	auto whiteTexture = std::make_shared<gl2d::Texture2D>(2, 2);
	uint32_t whitePixels[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};
	whiteTexture->setData(whitePixels, sizeof(whitePixels));

	auto grayTexture = std::make_shared<gl2d::Texture2D>(2, 2);
	uint32_t grayPixels[4] = {0xff808080, 0xff808080, 0xff808080, 0xff808080};
	grayTexture->setData(grayPixels, sizeof(grayPixels));

	window.clear(gl2d::Color::BLACK);
	TwoTextureDrawable twoTextures(blueShader, whiteTexture, grayTexture);
	window.draw(twoTextures);
	glFinish();

	expect("first quad samples the white texture", 25, 25, 0, 0, 255);
	/* Blue times the gray texel: half the blue of the quad next to it, not the same blue. */
	expect("second quad samples the gray texture", 125, 25, 0, 0, 128);

	/* --- Blend mode still ends a batch, custom shader or not --- */
	std::printf("Two blend modes inside one custom-shader draw:\n");
	window.clear(gl2d::Color::RED);
	TwoBlendModeDrawable twoBlendModes(blueShader);
	window.draw(twoBlendModes);
	glFinish();

	expect("ALPHA quad replaces the red background", 25, 25, 0, 0, 255);
	expect("ADD quad adds to it instead", 125, 25, 255, 0, 255);

	/* --- The regression the bracketing exists for: a batch that outlived its draw would be flushed
	 * with whatever uniforms the *next* draw set on the same shader. --- */
	std::printf("Uniforms of two draws sharing one shader:\n");
	window.clear(gl2d::Color::BLACK);

	gl2d::RectangleShape left(gl2d::Vec2(50.0f, 50.0f));
	gl2d::RectangleShape right(gl2d::Vec2(50.0f, 50.0f));
	right.setPosition(gl2d::Vec2(100.0f, 0.0f));

	tintShader->setFloat4("u_Tint", gl2d::Color::RED.toVec4());
	window.draw(left, tintShader);
	tintShader->setFloat4("u_Tint", gl2d::Color::GREEN.toVec4());
	window.draw(right, tintShader);
	glFinish();

	expect("first draw kept the tint it was submitted with", 25, 25, 255, 0, 0);
	expect("second draw got its own tint", 125, 25, 0, 255, 0);

	/* --- Same thing through SdfText, the class section 2.1 is about: its glyphs share one shader
	 * whose outline uniforms are set once per draw, so two texts must not share an outline. --- */
	auto font = std::make_shared<gl2d::SdfFont>("assets/Roboto-Regular.ttf");
	if (!font->isValid()) {
		std::printf("SKIP: assets/Roboto-Regular.ttf not loadable from the working directory\n");
	} else {
		std::printf("Two SdfText outlines:\n");
		window.clear(gl2d::Color::BLACK);

		gl2d::SdfText first(font, "HH", 90.0f);
		first.setPosition(gl2d::Vec2(5.0f, 5.0f));
		first.setOutlineColor(gl2d::Color::RED);
		first.setOutlineThickness(3.0f);

		gl2d::SdfText second(font, "HH", 90.0f);
		second.setPosition(gl2d::Vec2(5.0f, 100.0f));
		second.setOutlineColor(gl2d::Color::BLUE);
		second.setOutlineThickness(3.0f);

		window.draw(first);
		window.draw(second);
		window.setView(window.getView());
		glFinish();

		std::vector<unsigned char> pixels(SIZE * SIZE * 4);
		glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

		int reds = 0;
		int blues = 0;
		int whites = 0;
		for (int i = 0; i < SIZE * SIZE; ++i) {
			const unsigned char* p = &pixels[i * 4];
			if (p[0] > 150 && p[1] < 100 && p[2] < 100) ++reds;
			if (p[2] > 150 && p[0] < 100 && p[1] < 100) ++blues;
			if (p[0] > 200 && p[1] > 200 && p[2] > 200) ++whites;
		}

		std::printf("  (red outline pixels: %d, blue: %d, white fill: %d)\n", reds, blues, whites);
		check("the four glyphs rendered their fill", whites > 200);
		check("the first text kept its red outline", reds > 50);
		check("the second text kept its blue outline", blues > 50);
	}

	std::printf("\n%s\n", failures == 0 ? "ALL PASS" : "TESTS FAILED");
	return failures == 0 ? 0 : 1;
}
