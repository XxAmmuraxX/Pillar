#pragma once
#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/rotate_vector.hpp>


namespace Pillar {

	// Where an object is, how it is turned and how big it is, in 2D and 3D scenes.
	// If it has a parent, all three are relative to that parent: see Scene::ComputeWorldTransform.
	//
	// 2D code uses the helpers that take a vec2 or an angle. They change X, Y and the turn
	// around Z, and leave depth (Position.z) and any tilt alone.
	struct TransformComponent
	{
		glm::vec3 Position = { 0.0f, 0.0f, 0.0f };
		glm::quat Rotation = { 1.0f, 0.0f, 0.0f, 0.0f }; // w, x, y, z. Keep it at length 1.
		glm::vec3 Scale = { 1.0f, 1.0f, 1.0f };

		TransformComponent() = default;
		TransformComponent(const TransformComponent&) = default;
		TransformComponent& operator=(const TransformComponent&) = default;
		explicit TransformComponent(const glm::vec2& position)
			: Position(position, 0.0f) {}
		explicit TransformComponent(const glm::vec3& position)
			: Position(position) {}

		bool operator==(const TransformComponent& other) const
		{
			return Position == other.Position && Rotation == other.Rotation && Scale == other.Scale;
		}
		bool operator!=(const TransformComponent& other) const { return !(*this == other); }

		void Reset() { *this = TransformComponent(); }

		// Position
		glm::vec2 GetPosition2D() const { return { Position.x, Position.y }; }
		void SetPosition(const glm::vec3& position) { Position = position; }
		void SetPosition(const glm::vec2& position) { SetPosition(position.x, position.y); }
		void SetPosition(float x, float y)
		{
			Position.x = x;
			Position.y = y;
		}
		void Translate(const glm::vec3& delta) { Position += delta; }
		void Translate(const glm::vec2& delta) { Translate(delta.x, delta.y); }
		void Translate(float dx, float dy)
		{
			Position.x += dx;
			Position.y += dy;
		}

		// Rotation around Z in radians, counterclockwise. Reads back between -pi and pi.
		float GetRotationZ() const
		{
			// Twice the half angle atan2(z, w), without leaving that range.
			return std::atan2(2.0f * Rotation.w * Rotation.z, Rotation.w * Rotation.w - Rotation.z * Rotation.z);
		}
		void SetRotationZ(float radians)
		{
			if (Rotation.x == 0.0f && Rotation.y == 0.0f)
				Rotation = AroundZ(radians);
			else // Tilted: replace only the part that turns around Z.
				Rotation = glm::normalize(AroundZ(radians - GetRotationZ()) * Rotation);
		}
		void RotateZ(float deltaRadians) { SetRotationZ(GetRotationZ() + deltaRadians); }

		float GetRotationZDegrees() const { return glm::degrees(GetRotationZ()); }
		void SetRotationZDegrees(float degrees) { SetRotationZ(glm::radians(degrees)); }
		void RotateZDegrees(float deltaDegrees) { RotateZ(glm::radians(deltaDegrees)); }

		// Which way the object faces: its local -Z, as cameras and lights use it.
		glm::vec3 GetForward() const { return Rotation * glm::vec3(0.0f, 0.0f, -1.0f); }
		// Turns the object to face a point. Like Position, the point is relative to the parent.
		void LookAt(const glm::vec3& target, const glm::vec3& up = { 0.0f, 1.0f, 0.0f })
		{
			const glm::vec3 offset = target - Position;
			const float distance = glm::length(offset);
			if (distance < 1e-6f)
				return;
			const glm::vec3 back = -offset / distance;
			glm::vec3 right = glm::cross(up, back);
			if (glm::dot(right, right) < 1e-8f) // Straight along up: any side will do. Prefer the X axis.
				right = glm::cross(std::abs(back.z) < 0.9f ? glm::vec3(0.0f, 0.0f, back.y > 0.0f ? -1.0f : 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f), back);
			right = glm::normalize(right);
			Rotation = glm::normalize(glm::quat_cast(glm::mat3(right, glm::cross(back, right), back)));
		}

		// Scale
		glm::vec2 GetScale2D() const { return { Scale.x, Scale.y }; }
		void SetScale(const glm::vec3& scale) { Scale = scale; }
		void SetScale(const glm::vec2& scale) { SetScale(scale.x, scale.y); }
		void SetScale(float x, float y)
		{
			Scale.x = x;
			Scale.y = y;
		}
		void SetScale(float uniformScale) { Scale = glm::vec3(uniformScale); }
		void ScaleBy(const glm::vec3& factor) { Scale *= factor; }
		void ScaleBy(const glm::vec2& factor)
		{
			Scale.x *= factor.x;
			Scale.y *= factor.y;
		}
		void ScaleBy(float factor) { Scale *= factor; }

		void SetTRS(const glm::vec2& position, float rotationRadians, const glm::vec2& scale)
		{
			SetPosition(position);
			SetRotationZ(rotationRadians);
			SetScale(scale);
		}

		// Scale, then rotate, then move.
		glm::mat4 GetTransform() const
		{
			const glm::mat3 rotation = glm::mat3_cast(Rotation);
			return {
				glm::vec4(rotation[0] * Scale.x, 0.0f),
				glm::vec4(rotation[1] * Scale.y, 0.0f),
				glm::vec4(rotation[2] * Scale.z, 0.0f),
				glm::vec4(Position, 1.0f)
			};
		}

		// Splits a matrix back into position, rotation and scale.
		//
		// A matrix can't say which axis was flipped, so the scale keeps its current signs where it
		// can. A slant (a turned child of an unevenly stretched parent) has no place here and is lost.
		void SetFromMatrix(const glm::mat4& matrix)
		{
			Position = glm::vec3(matrix[3]);

			const glm::vec3 flips(std::copysign(1.0f, Scale.x), std::copysign(1.0f, Scale.y), std::copysign(1.0f, Scale.z));
			Scale = flips * glm::vec3(glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])), glm::length(glm::vec3(matrix[2])));

			constexpr float tooSmall = 1e-12f;
			if (std::abs(Scale.x) < tooSmall || std::abs(Scale.y) < tooSmall)
				return; // Squashed to nothing: the matrix no longer says how it was turned.

			// Take the scale out again, keep where X points and square the other axes up to it.
			glm::vec3 x = glm::vec3(matrix[0]) / Scale.x;
			glm::vec3 y = glm::vec3(matrix[1]) / Scale.y;
			y -= x * glm::dot(x, y);
			if (glm::length(y) < 1e-6f)
				return;
			y = glm::normalize(y);
			glm::vec3 z = glm::cross(x, y);

			if (glm::dot(z, glm::vec3(matrix[2])) * flips.z < 0.0f)
			{
				// The matrix mirrors the object and the signs didn't, or the other way round.
				Scale.x = -Scale.x;
				x = -x;
				z = -z;
			}
			Rotation = glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
		}

		// Each call builds the matrix. For many points, call GetTransform() once instead.
		glm::vec3 TransformPoint(const glm::vec3& local) const { return GetTransform() * glm::vec4(local, 1.0f); }
		glm::vec2 TransformPoint(const glm::vec2& local) const { return TransformPoint(glm::vec3(local, 0.0f)); }
		glm::vec3 TransformDirection(const glm::vec3& direction) const { return GetTransform() * glm::vec4(direction, 0.0f); }
		glm::vec2 TransformDirection(const glm::vec2& direction) const { return TransformDirection(glm::vec3(direction, 0.0f)); }

	private:
		static glm::quat AroundZ(float radians)
		{
			return { std::cos(radians * 0.5f), 0.0f, 0.0f, std::sin(radians * 0.5f) };
		}
	};

	static_assert(sizeof(TransformComponent) == 40, "Position, rotation and scale only: this is copied and read for every object");

} // namespace Pillar

namespace Pillar::Transform2D
{
	inline glm::vec2 Forward(float rotationRadians)
	{
		return glm::vec2(std::cos(rotationRadians), std::sin(rotationRadians));
	}

	inline glm::vec2 Right(float rotationRadians)
	{
		return glm::vec2(-std::sin(rotationRadians), std::cos(rotationRadians));
	}

	inline glm::vec2 RotateAround(const glm::vec2& point, const glm::vec2& pivot, float angleRadians)
	{
		glm::vec2 offset = point - pivot;
		glm::vec2 rotated = glm::rotate(offset, angleRadians);
		return rotated + pivot;
	}

	inline float LookAtAngle(const glm::vec2& from, const glm::vec2& to)
	{
		glm::vec2 dir = to - from;
		return std::atan2(dir.y, dir.x);
	}
}
