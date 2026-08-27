#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cmath>
#include <cstdio>
#include <memory>

/* Copy of RenderWindow's default vertex stage with one change: it subtracts (900, 900) from every
 * incoming position. Nothing on the CPU side can know about that displacement, which is exactly why
 * drawQuad/drawCircle must not cull a draw carrying a valid custom shader. */
static const char* SHIFT_BACK_VERTEX = R"(
#version 330 core
layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;
uniform mat4 u_ViewProjection;
out vec4 v_Color;
out vec2 v_TexCoord;
void main()
{
	v_Color = a_Color;
	v_TexCoord = a_TexCoord;
	gl_Position = u_ViewProjection * vec4(a_Position - vec3(900.0, 900.0, 0.0), 1.0);
}
)";

static const char* PASSTHROUGH_FRAGMENT = R"(
#version 330 core
layout(location = 0) out vec4 o_Color;
in vec4 v_Color;
in vec2 v_TexCoord;
uniform sampler2D u_Texture;
void main() { o_Color = v_Color * texture(u_Texture, v_TexCoord); }
)";

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-58s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}
static void pixelIs(const char* what, int sx, int sy, int h, int r, int g, int b) {
	unsigned char p[4] = {0, 0, 0, 0};
	glReadPixels(sx, h - sy, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
	bool ok = p[0] == r && p[1] == g && p[2] == b;
	std::printf("  %-58s %3d %3d %3d (expected %3d %3d %3d) %s\n", what, p[0], p[1], p[2], r, g, b,
			ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

int main() {
	gl2d::WindowProps props("Culling", 200, 200);
	gl2d::RenderWindow window(props);

	/* Window creation fails with no display (headless CI, no X server). The library degrades
	 * correctly -- every draw call becomes a no-op -- but the raw GL calls below would run through
	 * function pointers glad never got to load. 77 is CTest's conventional "skipped" code. */
	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}
	const int h = window.getHeight();

	std::printf("A quad far outside the view does not disturb the batch around it:\n");
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::RectangleShape before(gl2d::Vec2(40.0f, 40.0f));
	before.setPosition(gl2d::Vec2(20.0f, 20.0f));
	before.setColor(gl2d::Color(255, 0, 0));
	window.draw(before);

	gl2d::RectangleShape offscreen(gl2d::Vec2(40.0f, 40.0f));
	offscreen.setPosition(gl2d::Vec2(100000.0f, 100000.0f));
	offscreen.setColor(gl2d::Color(0, 0, 255));
	window.draw(offscreen);

	gl2d::CircleShape offscreenCircle(20.0f);
	offscreenCircle.setPosition(gl2d::Vec2(-100000.0f, -100000.0f));
	offscreenCircle.setColor(gl2d::Color(0, 0, 255));
	window.draw(offscreenCircle);

	gl2d::RectangleShape after(gl2d::Vec2(40.0f, 40.0f));
	after.setPosition(gl2d::Vec2(140.0f, 20.0f));
	after.setColor(gl2d::Color(0, 255, 0));
	window.draw(after);

	window.setView(window.getView());
	glFinish();
	pixelIs("quad drawn before the offscreen ones",  30,  30, h, 255,   0,   0);
	pixelIs("quad drawn after the offscreen ones",  150,  30, h,   0, 255,   0);
	check("no GL error from the offscreen quad/circle", glGetError() == GL_NO_ERROR);

	std::printf("A quad straddling the view edge still renders (conservative AABB test):\n");
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::RectangleShape straddling(gl2d::Vec2(40.0f, 40.0f));
	straddling.setPosition(gl2d::Vec2(190.0f, 190.0f));
	straddling.setColor(gl2d::Color(255, 255, 0));
	window.draw(straddling);
	window.setView(window.getView());
	glFinish();
	pixelIs("overlapping corner renders", 195, 195, h, 255, 255, 0);

	std::printf("Scrolling the view makes a previously culled quad visible:\n");
	gl2d::RectangleShape scrolled(gl2d::Vec2(40.0f, 40.0f));
	scrolled.setPosition(gl2d::Vec2(1000.0f, 1000.0f));
	scrolled.setColor(gl2d::Color(255, 0, 255));

	window.clear(gl2d::Color(0, 0, 0));
	window.draw(scrolled);
	window.setView(window.getView());
	glFinish();
	pixelIs("not visible under the default view", 20, 20, h, 0, 0, 0);

	window.clear(gl2d::Color(0, 0, 0));
	window.setView(gl2d::View(gl2d::Vec2(1020.0f, 1020.0f), gl2d::Vec2(200.0f, 200.0f)));
	window.draw(scrolled);
	window.setView(window.getView());
	glFinish();
	pixelIs("visible once the view scrolls onto it", 100, 100, h, 255, 0, 255);

	std::printf("A rotated view's conservative bounds still show a shape inside the actual view:\n");
	window.clear(gl2d::Color(0, 0, 0));
	gl2d::View rotatedView(gl2d::Vec2(100.0f, 100.0f), gl2d::Vec2(200.0f, 200.0f));
	rotatedView.setRotation(45.0f);
	window.setView(rotatedView);
	gl2d::RectangleShape centered(gl2d::Vec2(20.0f, 20.0f));
	centered.setPosition(gl2d::Vec2(90.0f, 90.0f));
	centered.setColor(gl2d::Color(0, 255, 255));
	window.draw(centered);
	window.setView(window.getDefaultView());
	glFinish();
	pixelIs("shape near the rotated view's center renders", 100, 100, h, 0, 255, 255);

	std::printf("A custom shader's vertex displacement is not second-guessed by the cull test:\n");
	window.clear(gl2d::Color(0, 0, 0));
	window.setView(window.getDefaultView());
	auto shiftBackShader = std::make_shared<gl2d::Shader>(SHIFT_BACK_VERTEX, PASSTHROUGH_FRAGMENT);
	check("the displacing shader compiled", shiftBackShader->isValid());

	/* Both shapes sit a thousand units past the default view's (0, 0)-(200, 200), so the CPU-side
	 * AABB test would reject them outright. SHIFT_BACK_VERTEX pulls them back to (100, 100)-(140, 140)
	 * and (100, 150)-(140, 190) in the vertex stage. The circle is the regression case: its cull test
	 * used to run before it looked at customShader, unlike the quad's. */
	gl2d::CircleShape displacedCircle(20.0f);
	displacedCircle.setPosition(gl2d::Vec2(1000.0f, 1000.0f));
	displacedCircle.setColor(gl2d::Color(0, 255, 0));
	window.draw(displacedCircle, shiftBackShader);

	gl2d::RectangleShape displacedQuad(gl2d::Vec2(40.0f, 40.0f));
	displacedQuad.setPosition(gl2d::Vec2(1000.0f, 1050.0f));
	displacedQuad.setColor(gl2d::Color(0, 0, 255));
	window.draw(displacedQuad, shiftBackShader);

	gl2d::PrimitiveArray displacedArray(gl2d::PrimitiveType::Triangles);
	displacedArray.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color(255, 255, 0)));
	displacedArray.append(gl2d::Vertex(gl2d::Vec2(40.0f, 0.0f), gl2d::Color(255, 255, 0)));
	displacedArray.append(gl2d::Vertex(gl2d::Vec2(40.0f, 40.0f), gl2d::Color(255, 255, 0)));
	displacedArray.setPosition(gl2d::Vec2(1000.0f, 900.0f));
	window.draw(displacedArray, shiftBackShader);

	window.setView(window.getView());
	glFinish();
	pixelIs("circle displaced back into view by its vertex shader", 120, 120, h,   0, 255,   0);
	pixelIs("quad displaced back into view by its vertex shader",   120, 170, h,   0,   0, 255);
	pixelIs("primitive displaced back into view by its vertex shader", 128, 15, h, 255, 255,   0);

	std::printf("Raw primitives are culled too, without disturbing the batch around them:\n");
	window.clear(gl2d::Color(0, 0, 0));
	window.setView(window.getDefaultView());

	gl2d::RectangleShape primNeighbour(gl2d::Vec2(40.0f, 40.0f));
	primNeighbour.setPosition(gl2d::Vec2(20.0f, 20.0f));
	primNeighbour.setColor(gl2d::Color(255, 0, 0));
	window.draw(primNeighbour);

	gl2d::ConvexShape offscreenConvex(4);
	offscreenConvex.setPoint(0, gl2d::Vec2(-20.0f, -20.0f));
	offscreenConvex.setPoint(1, gl2d::Vec2(20.0f, -20.0f));
	offscreenConvex.setPoint(2, gl2d::Vec2(20.0f, 20.0f));
	offscreenConvex.setPoint(3, gl2d::Vec2(-20.0f, 20.0f));
	offscreenConvex.setPosition(gl2d::Vec2(10000.0f, 10000.0f));
	offscreenConvex.setColor(gl2d::Color(0, 0, 255));
	window.draw(offscreenConvex);

	gl2d::PrimitiveArray offscreenArray(gl2d::PrimitiveType::Triangles);
	offscreenArray.append(gl2d::Vertex(gl2d::Vec2(0.0f, 0.0f), gl2d::Color(0, 0, 255)));
	offscreenArray.append(gl2d::Vertex(gl2d::Vec2(40.0f, 0.0f), gl2d::Color(0, 0, 255)));
	offscreenArray.append(gl2d::Vertex(gl2d::Vec2(40.0f, 40.0f), gl2d::Color(0, 0, 255)));
	offscreenArray.setPosition(gl2d::Vec2(-10000.0f, -10000.0f));
	window.draw(offscreenArray);

	gl2d::RectangleShape primAfter(gl2d::Vec2(40.0f, 40.0f));
	primAfter.setPosition(gl2d::Vec2(140.0f, 20.0f));
	primAfter.setColor(gl2d::Color(0, 255, 0));
	window.draw(primAfter);

	window.setView(window.getView());
	glFinish();
	pixelIs("quad drawn before the offscreen primitives",  30,  30, h, 255,   0,   0);
	pixelIs("quad drawn after the offscreen primitives",  150,  30, h,   0, 255,   0);
	check("no GL error from the offscreen primitives", glGetError() == GL_NO_ERROR);

	std::printf("A primitive that does draw still lands in submission order:\n");
	window.clear(gl2d::Color(0, 0, 0));

	gl2d::RectangleShape orderRed(gl2d::Vec2(200.0f, 200.0f));
	orderRed.setColor(gl2d::Color(255, 0, 0));
	window.draw(orderRed);

	/* Submitted between two batched quads: drawPrimitives now flushes the pending batch later than
	 * it used to (after building its vertices, once it knows it will draw), so this is what proves
	 * the move did not reorder anything. */
	gl2d::ConvexShape orderConvex(4);
	orderConvex.setPoint(0, gl2d::Vec2(-40.0f, -40.0f));
	orderConvex.setPoint(1, gl2d::Vec2(40.0f, -40.0f));
	orderConvex.setPoint(2, gl2d::Vec2(40.0f, 40.0f));
	orderConvex.setPoint(3, gl2d::Vec2(-40.0f, 40.0f));
	orderConvex.setPosition(gl2d::Vec2(100.0f, 100.0f));
	orderConvex.setColor(gl2d::Color(0, 255, 255));
	window.draw(orderConvex);

	gl2d::RectangleShape orderGreen(gl2d::Vec2(100.0f, 100.0f));
	orderGreen.setPosition(gl2d::Vec2(100.0f, 100.0f));
	orderGreen.setColor(gl2d::Color(0, 255, 0));
	window.draw(orderGreen);

	window.setView(window.getView());
	glFinish();
	pixelIs("batched red underneath the convex shape",  20,  20, h, 255,   0,   0);
	pixelIs("convex shape on top of the batched red",   80,  80, h,   0, 255, 255);
	pixelIs("quad batched afterwards on top of both", 120, 120, h,   0, 255,   0);

	std::printf("A convex shape's bounds cover its outline, not just its fill:\n");
	window.clear(gl2d::Color(0, 0, 0));

	/* Fill spans (210, 80)-(250, 120) -- entirely past the view's right edge. Only the 20-unit
	 * outline ring reaches back in, so this is culled unless the cached bounds took the outline
	 * vertices into account. */
	gl2d::ConvexShape outlinedConvex(4);
	outlinedConvex.setPoint(0, gl2d::Vec2(-20.0f, -20.0f));
	outlinedConvex.setPoint(1, gl2d::Vec2(20.0f, -20.0f));
	outlinedConvex.setPoint(2, gl2d::Vec2(20.0f, 20.0f));
	outlinedConvex.setPoint(3, gl2d::Vec2(-20.0f, 20.0f));
	outlinedConvex.setPosition(gl2d::Vec2(230.0f, 100.0f));
	outlinedConvex.setColor(gl2d::Color(255, 0, 0));
	outlinedConvex.setOutlineColor(gl2d::Color(255, 255, 0));
	outlinedConvex.setOutlineThickness(20.0f);
	window.draw(outlinedConvex);

	window.setView(window.getView());
	glFinish();
	pixelIs("outline reaching back into the view renders", 195, 100, h, 255, 255, 0);

	std::printf("A primitive that grows the shared buffer mid-batch still draws correctly:\n");
	window.clear(gl2d::Color(0, 0, 0));

	gl2d::RectangleShape growRed(gl2d::Vec2(200.0f, 200.0f));
	growRed.setColor(gl2d::Color(255, 0, 0));
	window.draw(growRed);

	/* More vertices than any primitive drawn so far, so ensurePrimitiveCapacity destroys and
	 * recreates the shared VAO/VBO -- and does so while growRed is still sitting in the quad batch,
	 * which only became possible once the flush moved after the cull test. */
	gl2d::ConvexShape growConvex(64);
	for (std::size_t i = 0; i < 64; ++i) {
		float angle = (static_cast<float>(i) / 64.0f) * 2.0f * 3.14159265f;
		growConvex.setPoint(i, gl2d::Vec2(std::cos(angle) * 50.0f, std::sin(angle) * 50.0f));
	}
	growConvex.setPosition(gl2d::Vec2(100.0f, 100.0f));
	growConvex.setColor(gl2d::Color(255, 0, 255));
	window.draw(growConvex);

	window.setView(window.getView());
	glFinish();
	pixelIs("quad batched before the reallocation",  20,  20, h, 255,   0,   0);
	pixelIs("primitive drawn after the reallocation", 100, 100, h, 255,   0, 255);
	check("no GL error from the mid-batch reallocation", glGetError() == GL_NO_ERROR);

	std::printf("A degenerate (zero-size) view culls nothing, matching the identity fallback:\n");
	window.clear(gl2d::Color(0, 0, 0));
	window.setView(gl2d::View(gl2d::Vec2(0.0f, 0.0f), gl2d::Vec2(0.0f, 0.0f)));
	gl2d::RectangleShape degenerate(gl2d::Vec2(40.0f, 40.0f));
	degenerate.setPosition(gl2d::Vec2(20.0f, 20.0f));
	degenerate.setColor(gl2d::Color(255, 128, 0));
	window.draw(degenerate);
	check("no GL error drawing under a degenerate view", glGetError() == GL_NO_ERROR);

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
