/* engine-cr.md, 4.2 and 4.4. Two 2D-affine specializations added to Mat4:
 *   - multiplyAffine2D, which Transformable::getGlobalTransform now composes ancestors with
 *     (12 multiplications per level instead of 64) -- it must give the same matrix as the general
 *     product for everything Transformable builds, parents included;
 *   - inverseAffine2D, behind Transform::getInverse -- the way to an exact hit-test on a rotated
 *     shape, where getGlobalBounds()' axis-aligned box also accepts the box's empty corners.
 * Also covers FloatRect::fromMinMax/getPosition/getSize (4.10). No GL context needed. */
#include "gl2d/Gl2d.hpp"
#include <cmath>
#include <cstdio>

static int fails = 0;
static void check(const char* what, bool ok) {
	std::printf("  %-72s %s\n", what, ok ? "OK" : "FAIL");
	if (!ok) ++fails;
}

static bool sameMatrix(const gl2d::Mat4& a, const gl2d::Mat4& b) {
	for (int i = 0; i < 16; ++i) {
		if (std::fabs(a.getData()[i] - b.getData()[i]) > 1e-4f) {
			return false;
		}
	}
	return true;
}

static bool samePoint(const gl2d::Vec2& a, const gl2d::Vec2& b) {
	return std::fabs(a.x - b.x) < 1e-3f && std::fabs(a.y - b.y) < 1e-3f;
}

static void place(gl2d::RectangleShape& shape, float x, float y, float angle, float sx, float sy, float ox, float oy) {
	shape.setPosition(gl2d::Vec2(x, y));
	shape.setRotation(angle);
	shape.setScale(gl2d::Vec2(sx, sy));
	shape.setOrigin(gl2d::Vec2(ox, oy));
}

int main() {
	std::printf("multiplyAffine2D:\n");
	gl2d::RectangleShape root(gl2d::Vec2(10.0f, 10.0f));
	gl2d::RectangleShape middle(gl2d::Vec2(10.0f, 10.0f));
	gl2d::RectangleShape leaf(gl2d::Vec2(10.0f, 10.0f));
	place(root, 120.0f, -35.0f, 33.0f, 1.5f, 0.75f, 4.0f, 2.0f);
	place(middle, -8.0f, 17.0f, -71.0f, -2.0f, 1.25f, 1.0f, 9.0f);
	place(leaf, 3.5f, 42.0f, 190.0f, 0.5f, 3.0f, -6.0f, 0.0f);
	middle.setParent(&root);
	leaf.setParent(&middle);

	check("equals the general product for two Transformable matrices",
			sameMatrix(root.getTransform().multiplyAffine2D(middle.getTransform()),
					root.getTransform() * middle.getTransform()));
	check("getGlobalTransform of a 3-level chain equals the general product",
			sameMatrix(leaf.getGlobalTransform(), root.getTransform() * middle.getTransform() * leaf.getTransform()));
	check("an unparented shape's global transform is its own",
			sameMatrix(root.getGlobalTransform(), root.getTransform()));

	std::printf("inverseAffine2D / Transform::getInverse:\n");
	gl2d::Transform transform(leaf.getGlobalTransform());
	gl2d::Transform inverse = transform.getInverse();
	gl2d::Vec2 point(37.0f, -12.5f);
	check("inverse undoes the transform", samePoint(inverse.transformPoint(transform.transformPoint(point)), point));
	check("transform undoes the inverse", samePoint(transform.transformPoint(inverse.transformPoint(point)), point));
	check("transform * inverse is the identity",
			sameMatrix(transform.getMatrix() * inverse.getMatrix(), gl2d::Mat4::identity()));

	gl2d::Transform flattened;
	flattened.translate(gl2d::Vec2(5.0f, 5.0f)).scale(gl2d::Vec2(0.0f, 2.0f));
	check("a non-invertible (zero-scale) transform inverts to the identity",
			sameMatrix(flattened.getInverse().getMatrix(), gl2d::Mat4::identity()));

	std::printf("exact hit-test on a rotated shape:\n");
	gl2d::RectangleShape diamond(gl2d::Vec2(100.0f, 100.0f));
	diamond.setOrigin(gl2d::Vec2(50.0f, 50.0f));
	diamond.setPosition(gl2d::Vec2(200.0f, 200.0f));
	diamond.setRotation(45.0f);
	gl2d::FloatRect localRect(0.0f, 0.0f, diamond.getSize().x, diamond.getSize().y);
	gl2d::Transform toLocal = gl2d::Transform(diamond.getGlobalTransform()).getInverse();

	gl2d::Vec2 emptyCorner(200.0f - 65.0f, 200.0f - 65.0f);
	check("an empty AABB corner is inside getGlobalBounds()", diamond.getGlobalBounds().contains(emptyCorner));
	check("... but outside the shape, through getInverse", !localRect.contains(toLocal.transformPoint(emptyCorner)));
	check("the center is inside the shape, through getInverse",
			localRect.contains(toLocal.transformPoint(gl2d::Vec2(200.0f, 200.0f))));

	std::printf("FloatRect helpers:\n");
	gl2d::FloatRect rect = gl2d::FloatRect::fromMinMax(gl2d::Vec2(-3.0f, 4.0f), gl2d::Vec2(7.0f, 10.0f));
	check("fromMinMax", rect == gl2d::FloatRect(-3.0f, 4.0f, 10.0f, 6.0f));
	check("getPosition", samePoint(rect.getPosition(), gl2d::Vec2(-3.0f, 4.0f)));
	check("getSize", samePoint(rect.getSize(), gl2d::Vec2(10.0f, 6.0f)));

	std::printf("%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
