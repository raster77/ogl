#include "gl2d/Gl2d.hpp"
#include <glad/gl.h>
#include <cstdio>
#include <cstdlib>

static int failures = 0;

/** @brief Reads one pixel of the window, `y` counted from the top as the engine's world is. */
static unsigned char readRed(gl2d::RenderWindow& window, int x, int y) {
	unsigned char pixel[4];
	window.setRenderTarget();
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glReadPixels(x, window.getHeight() - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
	return pixel[0];
}

static void expectNear(const char* what, int actual, int expected, int tolerance) {
	bool ok = std::abs(actual - expected) <= tolerance;
	std::printf("  %-62s %3d  (expected %3d +/- %d)  %s\n", what, actual, expected, tolerance,
			ok ? "OK" : "FAIL");
	if (!ok) ++failures;
}

/** @brief One frame: a white scene, lit by the layer, composited. */
static void frame(gl2d::RenderWindow& window, gl2d::LightLayer& lighting) {
	window.clear(gl2d::Color::WHITE);
	lighting.render(window, window.getView());
	lighting.composite(window);
}

int main() {
	gl2d::RenderWindow window(gl2d::WindowProps("LightLayerShadowVolumes", 200, 200));

	if (!window.getNativeWindow()) {
		std::printf("SKIP: no OpenGL context available\n");
		return 77;
	}

	/* 1. A long wall right next to the light, seen under nearly 180 degrees. Closing the volume with
	 * the single chord between the two extruded ends put that chord about 40px behind the light,
	 * leaving everything past it lit although it is in the wall's shadow. */
	{
		gl2d::LightLayer lighting(200, 200);
		lighting.setAmbientColor(gl2d::Color::BLACK);

		gl2d::Light light(90.0f, gl2d::Color::WHITE);
		light.setPosition(gl2d::Vec2(100.0f, 95.0f));
		light.setIntensity(3.0f);
		light.setFalloff(0.5f);
		lighting.addLight(light);

		gl2d::Occluder wall;
		wall.setAsRectangle(gl2d::Vec2(200.0f, 5.0f));
		wall.setPosition(gl2d::Vec2(0.0f, 100.0f));
		lighting.addOccluder(wall);

		frame(window, lighting);
		expectNear("long wall: just behind it, dark", readRed(window, 100, 115), 0, 2);
		expectNear("long wall: past the old chord, still dark", readRed(window, 100, 150), 0, 2);
		expectNear("long wall: near the light's reach, still dark", readRed(window, 100, 180), 0, 2);
		expectNear("long wall: on the light's side, lit", readRed(window, 100, 60), 255, 2);
		window.display();
	}

	/* 2. A light scaled to (1, 3) reaches three times farther along Y than along X. Measuring its
	 * world radius along X alone culled an occluder only its Y reach touches, which then cast no
	 * shadow at all. */
	{
		gl2d::LightLayer lighting(200, 200);
		lighting.setAmbientColor(gl2d::Color::BLACK);

		gl2d::Light light(30.0f, gl2d::Color::WHITE);
		light.setPosition(gl2d::Vec2(40.0f, 40.0f));
		light.setScale(gl2d::Vec2(1.0f, 3.0f));
		light.setIntensity(3.0f);
		light.setFalloff(0.5f);
		lighting.addLight(light);

		/* x 35..45, y 10..20: 20px above the light, beyond its X radius, within its Y reach. */
		gl2d::Occluder box;
		box.setAsRectangle(gl2d::Vec2(10.0f, 10.0f));
		box.setPosition(gl2d::Vec2(35.0f, 10.0f));
		lighting.addOccluder(box);

		frame(window, lighting);
		expectNear("scaled light: behind the box along Y, dark", readRed(window, 40, 4), 0, 2);
		expectNear("scaled light: in front of the box, lit", readRed(window, 40, 25), 255, 2);
		window.display();
	}

	if (failures != 0) {
		std::printf("FAIL (%d)\n", failures);
		return 1;
	}
	std::printf("PASS\n");
	return 0;
}
