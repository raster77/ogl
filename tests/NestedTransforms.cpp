#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <cmath>

/* Written when adding Transformable::setParent/getGlobalTransform (nested transforms, see
 * ../new-features.md, "Nested transforms"). Pure Transformable/Mat4 math -- no GL context needed,
 * the same way TransformCache.cpp and FloatRectHitTest.cpp exercise Transformable headless. */

static int fails = 0;

static void check(const char* what, bool condition) {
	std::printf("  %-56s %s\n", what, condition ? "OK" : "FAIL");
	if (!condition) ++fails;
}

static bool near(float a, float b, float eps = 1e-3f) {
	return std::fabs(a - b) <= eps;
}

static bool matricesEqual(const gl2d::Mat4& a, const gl2d::Mat4& b) {
	for (int i = 0; i < 16; ++i) {
		if (!near(a.getData()[i], b.getData()[i])) {
			return false;
		}
	}
	return true;
}

int main() {
	std::printf("No parent:\n");
	{
		gl2d::Transformable t;
		t.setPosition(gl2d::Vec2(3.0f, 4.0f));
		t.setRotation(30.0f);

		check("getParent is null by default", t.getParent() == nullptr);
		check("getGlobalTransform equals getTransform with no parent",
				matricesEqual(t.getGlobalTransform(), t.getTransform()));
	}

	std::printf("Single parent:\n");
	{
		gl2d::Transformable parent;
		parent.setPosition(gl2d::Vec2(100.0f, 0.0f));
		parent.setRotation(90.0f);

		gl2d::Transformable child;
		child.setPosition(gl2d::Vec2(10.0f, 0.0f));
		child.setParent(&parent);

		check("getParent reports the parent", child.getParent() == &parent);
		check("global transform composes parent then child",
				matricesEqual(child.getGlobalTransform(), parent.getTransform() * child.getTransform()));

		/* The parent's rotation carries its child's local +x offset onto its own +y: (100, 0) plus a
		 * 90 degree rotation of (10, 0) lands at (100, 10), not the (110, 0) plain addition would give
		 * -- the whole point of composing matrices rather than summing positions. */
		gl2d::Vec3 worldOrigin = gl2d::transformPoint2D(child.getGlobalTransform(), 0.0f, 0.0f);
		check("child's local origin lands where the parent's rotation puts it",
				near(worldOrigin.x, 100.0f) && near(worldOrigin.y, 10.0f));
	}

	std::printf("Three-level chain:\n");
	{
		gl2d::Transformable grandparent;
		grandparent.setPosition(gl2d::Vec2(10.0f, 20.0f));
		grandparent.setRotation(45.0f);
		grandparent.setScale(gl2d::Vec2(2.0f, 2.0f));

		gl2d::Transformable parent;
		parent.setPosition(gl2d::Vec2(5.0f, 0.0f));
		parent.setRotation(-15.0f);
		parent.setParent(&grandparent);

		gl2d::Transformable child;
		child.setPosition(gl2d::Vec2(1.0f, 2.0f));
		child.setParent(&parent);

		gl2d::Mat4 expected = grandparent.getTransform() * parent.getTransform() * child.getTransform();
		check("composes every ancestor in order, root first",
				matricesEqual(child.getGlobalTransform(), expected));
	}

	std::printf("Live updates (not cached):\n");
	{
		gl2d::Transformable parent;
		gl2d::Transformable child;
		child.setParent(&parent);

		gl2d::Vec3 before = gl2d::transformPoint2D(child.getGlobalTransform(), 0.0f, 0.0f);
		check("starts at the origin", near(before.x, 0.0f) && near(before.y, 0.0f));

		/* Nothing re-wires the parent link below -- getGlobalTransform must walk the chain again on
		 * every call, since child.getTransform() itself is cached and has no way to know the parent
		 * moved. */
		parent.setPosition(gl2d::Vec2(50.0f, 60.0f));
		gl2d::Vec3 after = gl2d::transformPoint2D(child.getGlobalTransform(), 0.0f, 0.0f);
		check("follows the parent after it moves, without re-calling setParent",
				near(after.x, 50.0f) && near(after.y, 60.0f));
	}

	std::printf("Detaching:\n");
	{
		gl2d::Transformable parent;
		parent.setPosition(gl2d::Vec2(1000.0f, 1000.0f));

		gl2d::Transformable child;
		child.setPosition(gl2d::Vec2(5.0f, 5.0f));
		child.setParent(&parent);
		child.setParent(nullptr);

		check("getParent reports null again", child.getParent() == nullptr);
		check("global transform reverts to the local one",
				matricesEqual(child.getGlobalTransform(), child.getTransform()));
	}

	std::printf("Cycle protection:\n");
	{
		gl2d::Transformable a;
		a.setParent(&a);
		check("refuses itself as parent", a.getParent() == nullptr);

		gl2d::Transformable b;
		gl2d::Transformable c;
		b.setParent(&a);
		c.setParent(&b);
		a.setParent(&c);
		check("refuses an indirect cycle, keeping the old parent", a.getParent() == nullptr);

		gl2d::Transformable other;
		a.setParent(&other);
		b.setParent(&c);
		check("refuses a direct two-object cycle", b.getParent() == &a);
		check("still accepts a valid parent", a.getParent() == &other);

		/* Would overflow the stack if any of the refused links above had been accepted. */
		check("getGlobalTransform terminates",
				matricesEqual(c.getGlobalTransform(),
						other.getTransform() * a.getTransform() * b.getTransform() * c.getTransform()));
	}

	std::printf("RectangleShape::getGlobalBounds with a parent:\n");
	{
		gl2d::RectangleShape parent(gl2d::Vec2(10.0f, 10.0f));
		parent.setPosition(gl2d::Vec2(100.0f, 200.0f));

		gl2d::RectangleShape child(gl2d::Vec2(4.0f, 6.0f));
		child.setPosition(gl2d::Vec2(1.0f, 2.0f));
		child.setParent(&parent);

		gl2d::FloatRect bounds = child.getGlobalBounds();
		check("bounds land at the parent's position plus the child's local one",
				near(bounds.left, 101.0f) && near(bounds.top, 202.0f) && near(bounds.width, 4.0f)
						&& near(bounds.height, 6.0f));

		parent.setPosition(gl2d::Vec2(300.0f, 300.0f));
		gl2d::FloatRect movedBounds = child.getGlobalBounds();
		check("bounds follow the parent after it moves",
				near(movedBounds.left, 301.0f) && near(movedBounds.top, 302.0f));
	}

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
