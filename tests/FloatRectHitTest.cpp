#include "gl2d/Gl2d.hpp"
#include <cstdio>
#include <cmath>

/* Written when adding FloatRect and getGlobalBounds() (RectangleShape, Sprite, CircleShape,
 * ConvexShape, NinePatchSprite) as a collision/hit-test helper. None of this needs a GL context --
 * getGlobalBounds() is pure Transformable math, the same way TransformCache.cpp exercises
 * RectangleShape::getTransform() headless. */

static int fails = 0;

static void check(const char* what, bool condition) {
	std::printf("  %-46s %s\n", what, condition ? "OK" : "FAIL");
	if (!condition) ++fails;
}

static bool near(float a, float b, float eps = 1e-3f) {
	return std::fabs(a - b) <= eps;
}

static bool boundsAre(const gl2d::FloatRect& r, float left, float top, float width, float height) {
	return near(r.left, left) && near(r.top, top) && near(r.width, width) && near(r.height, height);
}

int main() {
	std::printf("FloatRect::contains:\n");
	{
		gl2d::FloatRect r(0.0f, 0.0f, 10.0f, 10.0f);
		check("inside", r.contains(gl2d::Vec2(5.0f, 5.0f)));
		check("on the min edge (inclusive)", r.contains(gl2d::Vec2(0.0f, 0.0f)));
		check("on the max edge (exclusive)", !r.contains(gl2d::Vec2(10.0f, 5.0f)));
		check("outside", !r.contains(gl2d::Vec2(-1.0f, 5.0f)));

		/* left/top don't have to be the min corner: a negative width/height describes the same area. */
		gl2d::FloatRect flipped(10.0f, 10.0f, -10.0f, -10.0f);
		check("negative width/height normalized", flipped.contains(gl2d::Vec2(5.0f, 5.0f)));
	}

	std::printf("FloatRect::intersects:\n");
	{
		gl2d::FloatRect a(0.0f, 0.0f, 10.0f, 10.0f);
		check("overlapping", a.intersects(gl2d::FloatRect(5.0f, 5.0f, 10.0f, 10.0f)));
		check("touching edge only (exclusive)", !a.intersects(gl2d::FloatRect(10.0f, 0.0f, 10.0f, 10.0f)));
		check("disjoint", !a.intersects(gl2d::FloatRect(20.0f, 20.0f, 5.0f, 5.0f)));
		check("negative width/height normalized",
				a.intersects(gl2d::FloatRect(15.0f, 15.0f, -10.0f, -10.0f)));
	}

	std::printf("RectangleShape::getGlobalBounds:\n");
	{
		gl2d::RectangleShape shape(gl2d::Vec2(10.0f, 20.0f));
		check("identity transform", boundsAre(shape.getGlobalBounds(), 0.0f, 0.0f, 10.0f, 20.0f));

		shape.setPosition(gl2d::Vec2(3.0f, 4.0f));
		check("translated", boundsAre(shape.getGlobalBounds(), 3.0f, 4.0f, 10.0f, 20.0f));

		shape.setPosition(gl2d::Vec2());
		shape.setScale(gl2d::Vec2(2.0f, 2.0f));
		check("scaled", boundsAre(shape.getGlobalBounds(), 0.0f, 0.0f, 20.0f, 40.0f));

		shape.setScale(gl2d::Vec2(1.0f, 1.0f));
		shape.setRotation(90.0f);
		gl2d::FloatRect rotated = shape.getGlobalBounds();
		/* A 90 degree rotation about the origin turns the 10x20 box into a 20x10 one exactly -- no
		 * conservative over-estimate at that particular angle, regardless of rotation direction. */
		check("rotated 90 degrees swaps width/height",
				near(rotated.width, 20.0f) && near(rotated.height, 10.0f));

		shape.setRotation(0.0f);
		shape.setOutlineThickness(2.0f);
		check("positive outline widens every side",
				boundsAre(shape.getGlobalBounds(), -2.0f, -2.0f, 14.0f, 24.0f));

		shape.setOutlineThickness(-2.0f);
		check("negative outline stays inside the fill",
				boundsAre(shape.getGlobalBounds(), 0.0f, 0.0f, 10.0f, 20.0f));
	}

	std::printf("CircleShape::getGlobalBounds:\n");
	{
		gl2d::CircleShape shape(5.0f);
		check("identity transform", boundsAre(shape.getGlobalBounds(), 0.0f, 0.0f, 10.0f, 10.0f));

		shape.setPosition(gl2d::Vec2(2.0f, 3.0f));
		check("translated", boundsAre(shape.getGlobalBounds(), 2.0f, 3.0f, 10.0f, 10.0f));

		shape.setOutlineThickness(1.0f);
		check("positive outline widens every side",
				boundsAre(shape.getGlobalBounds(), 1.0f, 2.0f, 12.0f, 12.0f));

		shape.setOutlineThickness(-1.0f);
		check("negative outline stays inside the fill",
				boundsAre(shape.getGlobalBounds(), 2.0f, 3.0f, 10.0f, 10.0f));
	}

	std::printf("Sprite::getGlobalBounds:\n");
	{
		/* No texture needed: the local box comes entirely from the texture rect, which can be set
		 * independently (a sprite with no texture draws nothing, but still has a size). */
		gl2d::Sprite sprite;
		sprite.setTextureRect(gl2d::IntRect(0, 0, 16, 32));
		check("from texture rect", boundsAre(sprite.getGlobalBounds(), 0.0f, 0.0f, 16.0f, 32.0f));

		sprite.setTextureRect(gl2d::IntRect(0, 0, -16, 32));
		check("negative texture rect width has no effect (abs)",
				boundsAre(sprite.getGlobalBounds(), 0.0f, 0.0f, 16.0f, 32.0f));
	}

	std::printf("ConvexShape::getGlobalBounds:\n");
	{
		gl2d::ConvexShape empty;
		check("fewer than 3 points is an empty rect", empty.getGlobalBounds() == gl2d::FloatRect());

		gl2d::ConvexShape triangle(3);
		triangle.setPoint(0, gl2d::Vec2(0.0f, 0.0f));
		triangle.setPoint(1, gl2d::Vec2(10.0f, 0.0f));
		triangle.setPoint(2, gl2d::Vec2(0.0f, 10.0f));
		check("triangle bounds", boundsAre(triangle.getGlobalBounds(), 0.0f, 0.0f, 10.0f, 10.0f));

		triangle.setPosition(gl2d::Vec2(5.0f, 5.0f));
		check("translated", boundsAre(triangle.getGlobalBounds(), 5.0f, 5.0f, 10.0f, 10.0f));
	}

	std::printf("NinePatchSprite::getGlobalBounds:\n");
	{
		gl2d::NinePatchSprite panel;
		panel.setSize(gl2d::Vec2(50.0f, 30.0f));
		panel.setPosition(gl2d::Vec2(1.0f, 2.0f));
		check("from setSize", boundsAre(panel.getGlobalBounds(), 1.0f, 2.0f, 50.0f, 30.0f));
	}

	std::printf("Hit-test usage (two shapes' bounds):\n");
	{
		gl2d::RectangleShape a(gl2d::Vec2(10.0f, 10.0f));
		gl2d::RectangleShape b(gl2d::Vec2(10.0f, 10.0f));

		b.setPosition(gl2d::Vec2(5.0f, 5.0f));
		check("overlapping shapes", a.getGlobalBounds().intersects(b.getGlobalBounds()));

		b.setPosition(gl2d::Vec2(50.0f, 50.0f));
		check("separated shapes", !a.getGlobalBounds().intersects(b.getGlobalBounds()));
	}

	std::printf("\n%s\n", fails == 0 ? "ALL PASS" : "TESTS FAILED");
	return fails == 0 ? 0 : 1;
}
