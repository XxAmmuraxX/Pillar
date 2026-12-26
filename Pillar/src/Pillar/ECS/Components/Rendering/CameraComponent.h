#pragma once

#include "Pillar/Renderer/Projection.h"
#include "Pillar/Renderer/CornerShade.h"
#include "Pillar/Renderer/LightBeams.h"
#include "Pillar/Renderer/Reflections.h"
#include "Pillar/Renderer/SceneFinish.h"

#include <glm/glm.hpp>

namespace Pillar {

	enum class CameraProjection
	{
		Orthographic, // Things keep their size at any distance. For 2D.
		Perspective   // Distant things look smaller. For 3D.
	};

	/**
	 * @brief Component for in-game camera
	 * 
	 * Defines camera properties for rendering the scene during gameplay.
	 * Only one camera should be marked as Primary at a time.
	 * It looks along the object's local -Z, with +Y up.
	 */
	struct CameraComponent
	{
		CameraProjection Projection = CameraProjection::Orthographic;

		// Perspective only. The angle is from the bottom to the top of the picture, in radians.
		// There is no far plane: a perspective camera sees to any distance.
		float FieldOfView = 1.0471976f;  // 60 degrees
		float PerspectiveNear = 0.1f;    // Nothing closer is drawn

		// Orthographic only
		float OrthographicSize = 10.0f;  // Height of the orthographic view (in world units)
		float NearClip = -200.0f;        // Only what lies between these two distances is drawn.
		float FarClip = 200.0f;          // Negative ones are behind the camera.
		float Exposure = 1.0f;           // How much light it takes in. 2 makes meshes and their sky twice as bright.
		SceneFinish Finish;              // Glow around lamps, and how bright light ends up on the screen. Only for meshes and their sky
		CornerShade Corners;             // Dark corners and creases, where little light gets to. Only for meshes
		Reflections Mirrors;             // Mirrors, shiny floors and glass that show what is around them. Only for meshes
		LightBeams Beams;                // Light that one sees on its way through dust and fog
		bool Primary = true;             // Is this the primary/active camera?
		bool FixedAspectRatio = false;   // Keep aspect ratio fixed (for pixel-perfect games)

		CameraComponent() = default;
		CameraComponent(const CameraComponent&) = default;

		// Constructor with size
		CameraComponent(float size)
			: OrthographicSize(size) {}

		/**
		 * @brief Get the projection matrix for this camera
		 * @param aspectRatio Width/Height ratio of the viewport
		 */
		glm::mat4 GetProjectionMatrix(float aspectRatio) const
		{
			if (Projection == CameraProjection::Perspective)
				return PerspectiveProjection(FieldOfView, aspectRatio, PerspectiveNear);

			float orthoLeft = -OrthographicSize * aspectRatio * 0.5f;
			float orthoRight = OrthographicSize * aspectRatio * 0.5f;
			float orthoBottom = -OrthographicSize * 0.5f;
			float orthoTop = OrthographicSize * 0.5f;

			return OrthographicProjection(orthoLeft, orthoRight, orthoBottom, orthoTop, NearClip, FarClip);
		}

		/**
		 * @brief Get the view matrix based on entity transform
		 * @param position Camera position in world space
		 * @param rotation Camera rotation in radians
		 * @return View matrix (inverse transform)
		 */
		static glm::mat4 GetViewMatrix(const glm::vec2& position, float rotation)
		{
			glm::mat4 transform = glm::translate(glm::mat4(1.0f), glm::vec3(position, 0.0f));
			transform = glm::rotate(transform, rotation, glm::vec3(0, 0, 1));

			return glm::inverse(transform);
		}

		// From the object's place in the world. A camera has no size, so scale is left out.
		static glm::mat4 GetViewMatrix(const glm::mat4& world)
		{
			const glm::vec3 back = glm::normalize(glm::vec3(world[2]));
			const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(world[1]), back));
			const glm::mat3 toCamera = glm::transpose(glm::mat3(right, glm::cross(back, right), back));
			glm::mat4 view(toCamera);
			view[3] = glm::vec4(-(toCamera * glm::vec3(world[3])), 1.0f);
			return view;
		}
	};

} // namespace Pillar
