#ifndef MATH_HPP_
#define MATH_HPP_

#include "gl2d/ApiExport.hpp"

namespace gl2d {

/**
 * @brief Ratio of a circle's circumference to its diameter, as a single-precision constant.
 */
constexpr float PI = 3.14159265358979323846f;

/**
 * @brief Converts an angle expressed in degrees to radians.
 *
 * @param degrees Angle in degrees.
 * @return The equivalent angle in radians.
 */
constexpr float toRadians(float degrees) {
	return degrees * PI / 180.0f;
}

/**
 * @brief A two-component floating point vector.
 */
struct Vec2 {
	/** @brief First component. */
	float x;

	/** @brief Second component. */
	float y;

	/**
	 * @brief Builds the zero vector.
	 */
	constexpr Vec2() : x(0.0f), y(0.0f) {
	}

	/**
	 * @brief Builds a vector from its two components.
	 *
	 * @param x First component.
	 * @param y Second component.
	 */
	constexpr Vec2(float x, float y) : x(x), y(y) {
	}

	/**
	 * @brief Adds two vectors component-wise.
	 *
	 * @param other Vector to add.
	 * @return The component-wise sum.
	 */
	constexpr Vec2 operator+(const Vec2& other) const {
		return Vec2(x + other.x, y + other.y);
	}

	/**
	 * @brief Subtracts two vectors component-wise.
	 *
	 * @param other Vector to subtract.
	 * @return The component-wise difference.
	 */
	constexpr Vec2 operator-(const Vec2& other) const {
		return Vec2(x - other.x, y - other.y);
	}

	/**
	 * @brief Scales the vector by a scalar.
	 *
	 * @param scalar Scale factor applied to both components.
	 * @return The scaled vector.
	 */
	constexpr Vec2 operator*(float scalar) const {
		return Vec2(x * scalar, y * scalar);
	}

	/**
	 * @brief Negates both components.
	 *
	 * @return The opposite vector.
	 */
	constexpr Vec2 operator-() const {
		return Vec2(-x, -y);
	}

	/**
	 * @brief Adds a vector to this one, in place.
	 *
	 * @param other Vector to add.
	 * @return `*this`.
	 */
	constexpr Vec2& operator+=(const Vec2& other) {
		x += other.x;
		y += other.y;
		return *this;
	}

	/**
	 * @brief Subtracts a vector from this one, in place.
	 *
	 * @param other Vector to subtract.
	 * @return `*this`.
	 */
	constexpr Vec2& operator-=(const Vec2& other) {
		x -= other.x;
		y -= other.y;
		return *this;
	}

	/**
	 * @brief Scales this vector by a scalar, in place.
	 *
	 * @param scalar Scale factor applied to both components.
	 * @return `*this`.
	 */
	constexpr Vec2& operator*=(float scalar) {
		x *= scalar;
		y *= scalar;
		return *this;
	}

	/**
	 * @brief Tells whether both components are exactly equal to another vector's.
	 *
	 * @param other Vector to compare against.
	 * @return `true` if `x` and `y` both match (exact float comparison).
	 */
	constexpr bool operator==(const Vec2& other) const = default;
};

/**
 * @brief A three-component floating point vector.
 */
struct Vec3 {
	/** @brief First component. */
	float x;

	/** @brief Second component. */
	float y;

	/** @brief Third component. */
	float z;

	/**
	 * @brief Builds the zero vector.
	 */
	constexpr Vec3() : x(0.0f), y(0.0f), z(0.0f) {
	}

	/**
	 * @brief Builds a vector from its three components.
	 *
	 * @param x First component.
	 * @param y Second component.
	 * @param z Third component.
	 */
	constexpr Vec3(float x, float y, float z) : x(x), y(y), z(z) {
	}

	/**
	 * @brief Builds a vector by extending a 2D vector with a z component.
	 *
	 * @param xy Source x and y components.
	 * @param z Third component, defaults to zero.
	 */
	constexpr explicit Vec3(const Vec2& xy, float z = 0.0f) : x(xy.x), y(xy.y), z(z) {
	}

	/**
	 * @brief Adds two vectors component-wise.
	 *
	 * @param other Vector to add.
	 * @return The component-wise sum.
	 */
	constexpr Vec3 operator+(const Vec3& other) const {
		return Vec3(x + other.x, y + other.y, z + other.z);
	}

	/**
	 * @brief Subtracts two vectors component-wise.
	 *
	 * @param other Vector to subtract.
	 * @return The component-wise difference.
	 */
	constexpr Vec3 operator-(const Vec3& other) const {
		return Vec3(x - other.x, y - other.y, z - other.z);
	}

	/**
	 * @brief Scales the vector by a scalar.
	 *
	 * @param scalar Scale factor applied to all components.
	 * @return The scaled vector.
	 */
	constexpr Vec3 operator*(float scalar) const {
		return Vec3(x * scalar, y * scalar, z * scalar);
	}
};

/**
 * @brief A four-component floating point vector, typically used for colors or homogeneous coordinates.
 */
struct Vec4 {
	/** @brief First component. */
	float x;

	/** @brief Second component. */
	float y;

	/** @brief Third component. */
	float z;

	/** @brief Fourth component. */
	float w;

	/**
	 * @brief Builds the zero vector.
	 */
	constexpr Vec4() : x(0.0f), y(0.0f), z(0.0f), w(0.0f) {
	}

	/**
	 * @brief Builds a vector from its four components.
	 *
	 * @param x First component.
	 * @param y Second component.
	 * @param z Third component.
	 * @param w Fourth component.
	 */
	constexpr Vec4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {
	}

	/**
	 * @brief Builds a vector by extending a 3D vector with a w component.
	 *
	 * @param xyz Source x, y and z components.
	 * @param w Fourth component.
	 */
	constexpr Vec4(const Vec3& xyz, float w) : x(xyz.x), y(xyz.y), z(xyz.z), w(w) {
	}
};

/**
 * @brief A 4x4 column-major matrix, laid out to match OpenGL's expected uniform data.
 *
 * Only `rotateZ` carries `GL2D_API`, not the class: under `dllimport` every member of an exported
 * class counts as imported, and MSVC may then decline to inline the `constexpr` ones -- or reject
 * them in a constant expression -- which is exactly what this hot-path type must not lose.
 */
class Mat4 {
public:
	/**
	 * @brief Builds a matrix with all elements set to zero.
	 */
	constexpr Mat4() : elements{} {
	}

	/**
	 * @brief Builds a matrix with the given value on its diagonal and zero elsewhere.
	 *
	 * @param diagonal Value placed on the main diagonal.
	 */
	constexpr explicit Mat4(float diagonal) : elements{} {
		elements[0] = diagonal;
		elements[5] = diagonal;
		elements[10] = diagonal;
		elements[15] = diagonal;
	}

	/**
	 * @brief Builds the 4x4 identity matrix.
	 *
	 * @return The identity matrix.
	 */
	static constexpr Mat4 identity() {
		return Mat4(1.0f);
	}

	/**
	 * @brief Builds an orthographic projection matrix.
	 *
	 * @param left Left clipping plane.
	 * @param right Right clipping plane.
	 * @param bottom Bottom clipping plane.
	 * @param top Top clipping plane.
	 * @param nearPlane Near clipping plane.
	 * @param farPlane Far clipping plane.
	 * @return The orthographic projection matrix.
	 */
	static constexpr Mat4 ortho(float left, float right, float bottom, float top, float nearPlane,
			float farPlane) {
		Mat4 result = Mat4::identity();

		result.elements[0] = 2.0f / (right - left);
		result.elements[5] = 2.0f / (top - bottom);
		result.elements[10] = -2.0f / (farPlane - nearPlane);
		result.elements[12] = -(right + left) / (right - left);
		result.elements[13] = -(top + bottom) / (top - bottom);
		result.elements[14] = -(farPlane + nearPlane) / (farPlane - nearPlane);

		return result;
	}

	/**
	 * @brief Builds a translation matrix.
	 *
	 * @param translation Translation vector.
	 * @return The translation matrix.
	 */
	static constexpr Mat4 translate(const Vec3& translation) {
		Mat4 result = Mat4::identity();

		result.elements[12] = translation.x;
		result.elements[13] = translation.y;
		result.elements[14] = translation.z;

		return result;
	}

	/**
	 * @brief Applies a translation *after* an existing transform, without a full matrix product.
	 *
	 * Specialization of `operator*(const Mat4&)` for `transform * Mat4::translate(...)`, the shape
	 * every glyph of a `Text`/`SdfText` needs: translating on the right leaves the upper-left 3x3
	 * block untouched and only moves the translation column, which lands exactly on
	 * `transformPoint2D(transform, translation.x, translation.y)`. So this does six multiplications
	 * where the general product does sixty-four.
	 *
	 * Assumes an affine `transform`, i.e. a last row of `(0, 0, 0, 1)`, as every matrix built by
	 * `Transformable` is -- the same assumption `transformPoint2D` documents, and for the same
	 * reason: a projective matrix would also have its `w` row changed by the product, which this
	 * carries over unchanged.
	 *
	 * @param transform Transform the translation is applied after.
	 * @param translation Translation applied first, in `transform`'s local space.
	 * @return `transform * Mat4::translate(Vec3(translation, 0))`.
	 */
	static constexpr Mat4 translatedBy(const Mat4& transform, const Vec2& translation) {
		Mat4 result = transform;

		result.elements[12] = transform.elements[0] * translation.x
				+ transform.elements[4] * translation.y + transform.elements[12];
		result.elements[13] = transform.elements[1] * translation.x
				+ transform.elements[5] * translation.y + transform.elements[13];
		result.elements[14] = transform.elements[2] * translation.x
				+ transform.elements[6] * translation.y + transform.elements[14];

		return result;
	}

	/**
	 * @brief Builds a rotation matrix around the Z axis.
	 *
	 * @param angleRadians Rotation angle, in radians.
	 * @return The rotation matrix.
	 * @note Not `constexpr`, unlike the rest of this header: it needs `std::cos`/`std::sin`.
	 */
	GL2D_API static Mat4 rotateZ(float angleRadians);

	/**
	 * @brief Builds a scale matrix.
	 *
	 * @param scaleVector Per-axis scale factors.
	 * @return The scale matrix.
	 */
	static constexpr Mat4 scale(const Vec3& scaleVector) {
		Mat4 result = Mat4::identity();

		result.elements[0] = scaleVector.x;
		result.elements[5] = scaleVector.y;
		result.elements[10] = scaleVector.z;

		return result;
	}

	/**
	 * @brief Multiplies this matrix by another one.
	 *
	 * @param other Matrix to multiply with, applied first.
	 * @return The resulting matrix, equivalent to `(*this) * other`.
	 */
	constexpr Mat4 multiply(const Mat4& other) const {
		Mat4 result;

		for (int col = 0; col < 4; ++col) {
			for (int row = 0; row < 4; ++row) {
				float sum = 0.0f;
				for (int k = 0; k < 4; ++k) {
					sum += elements[k * 4 + row] * other.elements[col * 4 + k];
				}
				result.elements[col * 4 + row] = sum;
			}
		}

		return result;
	}

	/**
	 * @brief Multiplies this matrix by another one, both restricted to the XY plane.
	 *
	 * Specialization of `multiply(const Mat4&)` for two 2D affine matrices -- an upper-left 2x2 block,
	 * a translation in `x`/`y`, and identity everywhere else (a `z` row and column of `(0, 0, 1, 0)`,
	 * a last row of `(0, 0, 0, 1)`) -- which is every matrix `Transformable` and `Transform` build.
	 * Their product only changes those six values, so this does twelve multiplications where the
	 * general product does sixty-four; `Transformable::getGlobalTransform` runs one per ancestor on
	 * every draw of a parented shape.
	 *
	 * A matrix outside that shape (a projection, a nonzero `z` translation) gets a wrong result, not
	 * an approximate one: use `multiply` for those.
	 *
	 * @param other 2D affine matrix to multiply with, applied first.
	 * @return The resulting matrix, equal to `(*this) * other` for two such matrices.
	 */
	constexpr Mat4 multiplyAffine2D(const Mat4& other) const {
		const float* a = elements;
		const float* b = other.elements;
		Mat4 result = *this;

		result.elements[0] = a[0] * b[0] + a[4] * b[1];
		result.elements[1] = a[1] * b[0] + a[5] * b[1];
		result.elements[4] = a[0] * b[4] + a[4] * b[5];
		result.elements[5] = a[1] * b[4] + a[5] * b[5];
		result.elements[12] = a[0] * b[12] + a[4] * b[13] + a[12];
		result.elements[13] = a[1] * b[12] + a[5] * b[13] + a[13];

		return result;
	}

	/**
	 * @brief Inverts this matrix, restricted to the XY plane.
	 *
	 * Same 2D affine assumption as `multiplyAffine2D`, which is what makes a closed-form inverse of the
	 * 2x2 block plus a translation enough, with no general 4x4 inversion. Its use is bringing a world
	 * point back into a shape's local space, for an exact hit-test where `getGlobalBounds`' axis-aligned
	 * box would also accept a rotated shape's empty corners -- see `Transform::getInverse`.
	 *
	 * @return The inverse matrix, or the identity if this one is not invertible (a zero scale on an
	 * axis).
	 */
	constexpr Mat4 inverseAffine2D() const {
		float determinant = elements[0] * elements[5] - elements[4] * elements[1];
		if (determinant == 0.0f) {
			return Mat4::identity();
		}

		Mat4 result = *this;
		result.elements[0] = elements[5] / determinant;
		result.elements[1] = -elements[1] / determinant;
		result.elements[4] = -elements[4] / determinant;
		result.elements[5] = elements[0] / determinant;
		result.elements[12] = -(result.elements[0] * elements[12] + result.elements[4] * elements[13]);
		result.elements[13] = -(result.elements[1] * elements[12] + result.elements[5] * elements[13]);

		return result;
	}

	/**
	 * @brief Transforms a vector by this matrix.
	 *
	 * @param vector Vector to transform.
	 * @return The transformed vector.
	 */
	constexpr Vec4 multiply(const Vec4& vector) const {
		const float components[4] = { vector.x, vector.y, vector.z, vector.w };
		float result[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		for (int row = 0; row < 4; ++row) {
			float sum = 0.0f;
			for (int k = 0; k < 4; ++k) {
				sum += elements[k * 4 + row] * components[k];
			}
			result[row] = sum;
		}

		return Vec4(result[0], result[1], result[2], result[3]);
	}

	/**
	 * @brief Matrix-matrix multiplication operator.
	 *
	 * @param other Matrix to multiply with, applied first.
	 * @return The resulting matrix.
	 */
	constexpr Mat4 operator*(const Mat4& other) const {
		return multiply(other);
	}

	/**
	 * @brief Matrix-vector multiplication operator.
	 *
	 * @param vector Vector to transform.
	 * @return The transformed vector.
	 */
	constexpr Vec4 operator*(const Vec4& vector) const {
		return multiply(vector);
	}

	/**
	 * @brief Gives access to the raw column-major elements, ready to hand to `glUniformMatrix4fv`.
	 *
	 * @return Pointer to the first of the 16 matrix elements.
	 */
	constexpr const float* getData() const {
		return elements;
	}

private:
	/* Private with getData() as the only way in: exposing both an accessor and the raw array made
	 * one of the two redundant. The static builders above are members, so they still write it. */
	float elements[16];
};

/**
 * @brief Transforms a point lying in the z = 0 plane by a matrix.
 *
 * Specialization of `Mat4::operator*(const Vec4&)` for 2D geometry: with `z = 0` and `w = 1`, only
 * six of the matrix's sixteen values contribute, so this does six multiplications where the general
 * product does sixteen. Every quad corner and every circle point goes through it.
 *
 * Assumes an affine transform, i.e. a last row of `(0, 0, 0, 1)`, as every matrix built by
 * `Transformable` is: w comes out as 1, so the perspective divide this skips is a no-op. A
 * projective matrix passed here -- from a user-defined `Drawable` calling `RenderWindow::drawQuad`
 * or `drawCircle` -- would yield wrong geometry rather than an error.
 *
 * @param transform Local-to-world transform to apply.
 * @param x Point's local x coordinate.
 * @param y Point's local y coordinate.
 * @return The transformed point.
 */
constexpr Vec3 transformPoint2D(const Mat4& transform, float x, float y) {
	const float* m = transform.getData();

	return Vec3(
			m[0] * x + m[4] * y + m[12],
			m[1] * x + m[5] * y + m[13],
			m[2] * x + m[6] * y + m[14]);
}

/**
 * @brief Transforms a local-space axis-aligned box and reduces its four transformed corners back to
 * an axis-aligned box.
 *
 * Conservative under rotation: the result can be larger than the shape actually occupies once
 * rotated, the same trade-off `RenderWindow`'s own view-culling test makes for the same reason (see
 * `RenderWindow::isVisible`). Shared by every built-in shape's `getGlobalBounds()` so they can't
 * drift apart on how a rotated bounding box is computed.
 *
 * @param transform Local-to-world transform.
 * @param localMin Local-space minimum corner of the box.
 * @param localMax Local-space maximum corner of the box.
 * @param outMin Receives the transformed box's minimum corner.
 * @param outMax Receives the transformed box's maximum corner.
 */
constexpr void transformAabb(const Mat4& transform, const Vec2& localMin, const Vec2& localMax,
		Vec2& outMin, Vec2& outMax) {
	Vec3 corners[4] = {
		transformPoint2D(transform, localMin.x, localMin.y),
		transformPoint2D(transform, localMax.x, localMin.y),
		transformPoint2D(transform, localMax.x, localMax.y),
		transformPoint2D(transform, localMin.x, localMax.y),
	};

	outMin = Vec2(corners[0].x, corners[0].y);
	outMax = outMin;
	for (int i = 1; i < 4; ++i) {
		outMin.x = (corners[i].x < outMin.x) ? corners[i].x : outMin.x;
		outMin.y = (corners[i].y < outMin.y) ? corners[i].y : outMin.y;
		outMax.x = (corners[i].x > outMax.x) ? corners[i].x : outMax.x;
		outMax.y = (corners[i].y > outMax.y) ? corners[i].y : outMax.y;
	}
}

/**
 * @brief Straight-line distance between two points.
 *
 * Not `constexpr` like the rest of this file: `std::sqrt` isn't, for the same reason
 * `Mat4::rotateZ` lives in `Math.cpp` instead of here. Shared by `Path2D`'s own curve/arc
 * flattening (`buildEllipseArcPoints`/`buildQuadraticBezierPoints`/`buildCubicBezierPoints`) and
 * `Canvas`'s equivalent geometry, rather than each recomputing it by hand.
 *
 * @param a First point.
 * @param b Second point.
 * @return The straight-line distance between `a` and `b`.
 */
GL2D_API float distance(const Vec2& a, const Vec2& b);

} /* namespace gl2d */

#endif /* MATH_HPP_ */
