/* engine-cr.md, 2.3: drawQuad compensates for a RenderTexture's upside-down storage
 * (Texture2D::arePixelsFlipped), drawPrimitives did not -- both overloads copied texCoord as
 * given. Canvas routes a CanvasPattern through drawPrimitives for every antialiased quad and every
 * fill()/stroke(), so the same RenderTexture-backed pattern came out upright or upside down
 * depending on setAntialiasing. The source here is a 200x200 RenderTexture, red on its top half and
 * blue on its bottom half; everything below samples it top-down and must see red above blue. */
#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>

static int fails = 0;
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - 1 - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static void flush(gl2d::RenderWindow& window) {
	window.setView(window.getView());
	glFinish();
}

/* The quad (20,20)-(120,120) mapping the whole texture, as two triangles. */
static void buildQuad(gl2d::Vertex* v) {
	const float x0 = 20.0f, y0 = 20.0f, x1 = 120.0f, y1 = 120.0f;
	const gl2d::Vec2 pos[6] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y0}, {x1, y1}, {x0, y1}};
	const gl2d::Vec2 uv[6] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
	for (int i = 0; i < 6; ++i) {
		v[i] = gl2d::Vertex(pos[i]);
		v[i].texCoord = uv[i];
	}
}

/* Samples (70,30) and (70,110): the quad's upper and lower parts, at texture v = 0.1 and 0.9. */
static void checkUpright(const char* label, int h, bool upright = true) {
	std::printf("%s:\n", label);
	if (upright) {
		pixelIs("upper part samples the texture's top (red)", 70, 30, h, 255, 0, 0);
		pixelIs("lower part samples the texture's bottom (blue)", 70, 110, h, 0, 0, 255);
	} else {
		pixelIs("upper part, storage order (blue)", 70, 30, h, 0, 0, 255);
		pixelIs("lower part, storage order (red)", 70, 110, h, 255, 0, 0);
	}
}

int main() {
	gl2d::WindowProps props("DrawPrimitivesFlippedTexture", 200, 200);
	gl2d::RenderWindow window(props);

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();

	gl2d::RenderTexture source(200, 200);
	if (!source.isValid()) {
		std::printf("FAIL: RenderTexture could not be created\n");
		return 1;
	}
	window.clear(source, gl2d::Color(0, 0, 255));
	gl2d::RectangleShape top(gl2d::Vec2(200.0f, 100.0f));
	top.setColor(gl2d::Color(255, 0, 0));
	window.draw(top, gl2d::RenderStates(gl2d::BlendMode::NONE));
	window.display(source);
	const std::shared_ptr<gl2d::Texture2D>& texture = source.getTexture();

	gl2d::Vertex quad[6];
	buildQuad(quad);

	window.clear(gl2d::Color(0, 0, 0));
	gl2d::Sprite sprite(texture);
	sprite.setPosition(gl2d::Vec2(20.0f, 20.0f));
	sprite.setScale(gl2d::Vec2(0.5f, 0.5f));
	window.draw(sprite);
	flush(window);
	checkUpright("Reference: Sprite through drawQuad", h);

	window.clear(gl2d::Color(0, 0, 0));
	window.drawPrimitives(gl2d::Mat4::identity(), quad, 6, gl2d::PrimitiveType::Triangles, nullptr,
			gl2d::BlendMode::ALPHA, texture);
	flush(window);
	checkUpright("drawPrimitives", h);

	gl2d::PrimitiveCache cache;
	window.clear(gl2d::Color(0, 0, 0));
	window.drawPrimitives(cache, false, gl2d::Mat4::identity(), quad, 6,
			gl2d::PrimitiveType::Triangles, nullptr, gl2d::BlendMode::ALPHA, texture);
	flush(window);
	checkUpright("drawPrimitives with a PrimitiveCache", h);

	/* Nothing the caller reports changed, but the flip did: the cache must rebuild rather than
	 * keep the texCoords it mirrored for the flipped texture. */
	texture->setPixelsFlipped(false);
	window.clear(gl2d::Color(0, 0, 0));
	window.drawPrimitives(cache, false, gl2d::Mat4::identity(), quad, 6,
			gl2d::PrimitiveType::Triangles, nullptr, gl2d::BlendMode::ALPHA, texture);
	flush(window);
	checkUpright("PrimitiveCache rebuilt when the flip changes", h, false);
	texture->setPixelsFlipped(true);

	gl2d::Canvas canvas(window);
	canvas.setFillPattern(canvas.createPattern(texture, gl2d::PatternRepetition::NoRepeat));
	for (bool antialiasing : {false, true}) {
		window.clear(gl2d::Color(0, 0, 0));
		canvas.setAntialiasing(antialiasing);
		canvas.fillRect(20.0f, 20.0f, 100.0f, 100.0f);
		flush(window);
		checkUpright(antialiasing ? "Canvas pattern fillRect, antialiasing on"
				: "Canvas pattern fillRect, antialiasing off", h);
	}

	window.clear(gl2d::Color(0, 0, 0));
	canvas.setAntialiasing(false);
	canvas.beginPath();
	canvas.rect(20.0f, 20.0f, 100.0f, 100.0f);
	canvas.fill();
	flush(window);
	checkUpright("Canvas pattern fill() of a path", h);

	std::printf(fails == 0 ? "PASS\n" : "FAIL (%d)\n", fails);
	return fails == 0 ? 0 : 1;
}
