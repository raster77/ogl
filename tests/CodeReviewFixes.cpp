#include "gl2d/Gl2d.hpp"
#include "gl2d/GlyphShelfPacker.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <memory>
#include <vector>

/* Outputs the interpolated texture coordinate as red/green: shows whether drawPrimitives hands a
 * custom shader the caller's texCoords or zeroes them. */
static const char* TEXCOORD_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
void main() { o_Color = vec4(v_TexCoord, 0.0, 1.0); }
)";

/* Samples u_Texture: shows whether drawPrimitives binds the caller's texture for a custom shader. */
static const char* SAMPLE_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = texture(u_Texture, vec2(0.5, 0.5)); }
)";

/* Flat color from a uniform: the value read is the one current when the draw call is issued. */
static const char* UNIFORM_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform vec4 u_Color;
void main() { o_Color = u_Color; }
)";

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}
static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b, int tolerance = 0) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	auto near = [tolerance](int a, int b) { return a - b <= tolerance && b - a <= tolerance; };
	bool ok = near(p[0], r) && near(p[1], g) && near(p[2], b);
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

/* Two passes from inside a Drawable's draw, with the uniform changed in between: the first pass
 * covers the whole window, the second only its left half. */
class TwoPasses : public gl2d::Drawable {
public:
	explicit TwoPasses(std::shared_ptr<gl2d::Shader> shader) : shader(std::move(shader)) {
	}

protected:
	void draw(gl2d::RenderWindow& target, const gl2d::RenderStates&) const override {
		shader->setFloat4("u_Color", gl2d::Vec4(1.0f, 0.0f, 0.0f, 1.0f));
		target.drawPass(gl2d::Vec2(200.0f, 200.0f), nullptr, shader);
		shader->setFloat4("u_Color", gl2d::Vec4(0.0f, 1.0f, 0.0f, 1.0f));
		target.drawPass(gl2d::Vec2(100.0f, 200.0f), nullptr, shader);
	}

private:
	std::shared_ptr<gl2d::Shader> shader;
};

static void glyphShelfPackerKeepsRow() {
	std::printf("GlyphShelfPacker: a rejected glyph does not close the current row:\n");
	std::vector<uint8_t> atlas(16 * 16, 0);
	gl2d::GlyphShelfPacker packer(atlas, 16, 0);
	std::vector<unsigned char> bitmap(10 * 10, 255);
	gl2d::Vec2 min, max;

	check("10x10 packs on row 0",
			packer.pack(bitmap.data(), 10, 10, min, max) == gl2d::GlyphShelfPacker::Result::Packed);
	check("10x8 fits neither row 0 nor a new row",
			packer.pack(bitmap.data(), 10, 8, min, max) == gl2d::GlyphShelfPacker::Result::AtlasFull);
	check("6x6 still packs",
			packer.pack(bitmap.data(), 6, 6, min, max) == gl2d::GlyphShelfPacker::Result::Packed);
	check("... at the end of row 0, not on a row the rejection opened",
			min.x == 10.0f / 16.0f && min.y == 0.0f);
}

int main() {
	glyphShelfPackerKeepsRow();

	gl2d::RenderWindow window(gl2d::WindowProps("CodeReviewFixes", 200, 200));
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return fails == 0 ? 77 : 1;
	}
	const int h = window.getHeight();
	const gl2d::Color background(0, 0, 255);
	const gl2d::Color fill(255, 0, 0);
	const gl2d::Color outline(0, 255, 0);

	std::printf("A negative (inward) outline is drawn over the fill:\n");
	window.clear(background);
	gl2d::RectangleShape rect(gl2d::Vec2(40.0f, 40.0f));
	rect.setPosition(gl2d::Vec2(10.0f, 10.0f));
	rect.setColor(fill);
	rect.setOutlineColor(outline);
	rect.setOutlineThickness(-5.0f);
	window.draw(rect);

	gl2d::CircleShape circle(20.0f, 64);
	circle.setPosition(gl2d::Vec2(80.0f, 10.0f));
	circle.setColor(fill);
	circle.setOutlineColor(outline);
	circle.setOutlineThickness(-5.0f);
	window.draw(circle);

	gl2d::ConvexShape convex(4);
	convex.setPoint(0, gl2d::Vec2(0.0f, 0.0f));
	convex.setPoint(1, gl2d::Vec2(40.0f, 0.0f));
	convex.setPoint(2, gl2d::Vec2(40.0f, 40.0f));
	convex.setPoint(3, gl2d::Vec2(0.0f, 40.0f));
	convex.setPosition(gl2d::Vec2(150.0f, 10.0f));
	convex.setColor(fill);
	convex.setOutlineColor(outline);
	convex.setOutlineThickness(-5.0f);
	window.draw(convex);
	flush(window);

	pixelIs("rectangle: inside the inward band", 12, 30, h, 0, 255, 0);
	pixelIs("rectangle: center keeps the fill", 30, 30, h, 255, 0, 0);
	pixelIs("rectangle: outside stays background", 7, 30, h, 0, 0, 255);
	pixelIs("circle: inside the inward band", 82, 30, h, 0, 255, 0);
	pixelIs("circle: center keeps the fill", 100, 30, h, 255, 0, 0);
	pixelIs("convex: inside the inward band", 152, 30, h, 0, 255, 0);
	pixelIs("convex: center keeps the fill", 170, 30, h, 255, 0, 0);

	std::printf("A translucent fill shows the background, not the outline, inside:\n");
	window.clear(background);
	gl2d::RectangleShape glassRect(gl2d::Vec2(40.0f, 40.0f));
	glassRect.setPosition(gl2d::Vec2(10.0f, 10.0f));
	glassRect.setColor(gl2d::Color(255, 0, 0, 0));
	glassRect.setOutlineColor(outline);
	glassRect.setOutlineThickness(4.0f);
	window.draw(glassRect);

	gl2d::CircleShape glassCircle(20.0f, 64);
	glassCircle.setPosition(gl2d::Vec2(80.0f, 10.0f));
	glassCircle.setColor(gl2d::Color(255, 0, 0, 0));
	glassCircle.setOutlineColor(outline);
	glassCircle.setOutlineThickness(4.0f);
	window.draw(glassCircle);
	flush(window);

	pixelIs("rectangle: interior is background", 30, 30, h, 0, 0, 255);
	pixelIs("rectangle: ring outside the edge", 8, 30, h, 0, 255, 0);
	pixelIs("circle: interior is background", 100, 30, h, 0, 0, 255);
	pixelIs("circle: ring outside the rim", 78, 30, h, 0, 255, 0);

	std::printf("drawPrimitives with a custom shader keeps texCoords and texture:\n");
	auto texCoordShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			TEXCOORD_FRAGMENT);
	auto sampleShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			SAMPLE_FRAGMENT);
	auto texture = std::make_shared<gl2d::Texture2D>(1, 1);
	const unsigned char yellow[4] = {255, 255, 0, 255};
	texture->setData(yellow, 4);

	gl2d::Vertex quad[4] = { gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f)), gl2d::Vertex(gl2d::Vec2(40.0f, 0.0f)),
			gl2d::Vertex(gl2d::Vec2(40.0f, 40.0f)), gl2d::Vertex(gl2d::Vec2(0.0f, 40.0f)) };
	for (gl2d::Vertex& vertex : quad) {
		vertex.texCoord = gl2d::Vec2(1.0f, 0.0f);
	}

	window.clear(background);
	window.drawPrimitives(gl2d::Mat4::translate(gl2d::Vec3(10.0f, 10.0f, 0.0f)), quad, 4,
			gl2d::PrimitiveType::TriangleFan, texCoordShader);
	window.drawPrimitives(gl2d::Mat4::translate(gl2d::Vec3(80.0f, 10.0f, 0.0f)), quad, 4,
			gl2d::PrimitiveType::TriangleFan, sampleShader, gl2d::BlendMode::ALPHA, texture);
	flush(window);
	pixelIs("texCoord (1, 0) reaches the shader", 30, 30, h, 255, 0, 0);
	pixelIs("the texture is bound for the shader", 100, 30, h, 255, 255, 0);

	std::printf("drawPass is never deferred, even inside a Drawable's draw:\n");
	auto uniformShader = std::make_shared<gl2d::Shader>(gl2d::RenderWindow::getDefaultVertexSource(),
			UNIFORM_FRAGMENT);
	window.clear(background);
	window.draw(TwoPasses(uniformShader));
	flush(window);
	pixelIs("second pass (left half) uses its own color", 50, 100, h, 0, 255, 0);
	pixelIs("first pass (right half) keeps its own color", 150, 100, h, 255, 0, 0);

	/* Only one dimension negative: with both, the misplaced side quads happen to span the corners
	 * anyway, so the notches only show when the signs differ. */
	std::printf("strokeRect with a negative width has square corners:\n");
	window.clear(background);
	gl2d::Canvas canvas(window);
	canvas.setAntialiasing(false);
	canvas.setStrokeColor(outline);
	canvas.setLineWidth(4.0f);
	canvas.strokeRect(150.0f, 30.0f, -100.0f, 80.0f);
	flush(window);
	pixelIs("top-left outer corner", 49, 29, h, 0, 255, 0);
	pixelIs("bottom-right outer corner", 150, 110, h, 0, 255, 0);
	pixelIs("inside the frame stays background", 100, 70, h, 0, 0, 255);

	check("no GL error", glGetError() == GL_NO_ERROR);
	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
