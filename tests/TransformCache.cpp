#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <cmath>

static int fails = 0;

/* Recomputes the transform the way Transformable used to, uncached, as an oracle. */
static gl2d::Mat4 reference(const gl2d::Vec2& pos, float rot, const gl2d::Vec2& scl,
		const gl2d::Vec2& org) {
	return gl2d::Mat4::translate(gl2d::Vec3(pos, 0.0f))
			* gl2d::Mat4::rotateZ(gl2d::toRadians(rot))
			* gl2d::Mat4::scale(gl2d::Vec3(scl.x, scl.y, 1.0f))
			* gl2d::Mat4::translate(gl2d::Vec3(-org.x, -org.y, 0.0f));
}

static void same(const char* what, const gl2d::Mat4& a, const gl2d::Mat4& b) {
	for (int i = 0; i < 16; ++i) {
		if (std::fabs(a.getData()[i] - b.getData()[i]) > 1e-5f) {
			std::printf("  %-42s FAIL (element %d: %f != %f)\n", what, i, a.getData()[i], b.getData()[i]);
			++fails;
			return;
		}
	}
	std::printf("  %-42s OK\n", what);
}

int main() {
	gl2d::RectangleShape shape(gl2d::Vec2(10.0f, 10.0f));
	gl2d::Vec2 pos(0, 0), scl(1, 1), org(0, 0);
	float rot = 0.0f;

	std::printf("The cache follows each of the seven mutators:\n");
	same("initial state", shape.getTransform(), reference(pos, rot, scl, org));

	shape.setPosition(gl2d::Vec2(3, 4));   pos = gl2d::Vec2(3, 4);
	same("setPosition", shape.getTransform(), reference(pos, rot, scl, org));

	shape.move(gl2d::Vec2(1, -2));         pos = gl2d::Vec2(4, 2);
	same("move", shape.getTransform(), reference(pos, rot, scl, org));

	shape.setRotation(30.0f);              rot = 30.0f;
	same("setRotation", shape.getTransform(), reference(pos, rot, scl, org));

	shape.rotate(15.0f);                   rot = 45.0f;
	same("rotate", shape.getTransform(), reference(pos, rot, scl, org));

	shape.setScale(gl2d::Vec2(2, 3));      scl = gl2d::Vec2(2, 3);
	same("setScale", shape.getTransform(), reference(pos, rot, scl, org));

	shape.scale(gl2d::Vec2(0.5f, 2.0f));   scl = gl2d::Vec2(1, 6);
	same("scale", shape.getTransform(), reference(pos, rot, scl, org));

	shape.setOrigin(gl2d::Vec2(5, 5));     org = gl2d::Vec2(5, 5);
	same("setOrigin", shape.getTransform(), reference(pos, rot, scl, org));

	/* Two calls in a row must hand back the very same object: the reference stays valid as long as
	 * nothing changed. */
	const gl2d::Mat4& first = shape.getTransform();
	const gl2d::Mat4& second = shape.getTransform();
	bool stable = &first == &second;
	std::printf("  %-42s %s\n", "repeated calls with nothing changed", stable ? "OK" : "FAIL");
	if (!stable) ++fails;

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
