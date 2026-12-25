#pragma once

#include "BroodVoices.h"
#include "Film.h"
#include "MotherBody.h"
#include "Stage.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

// One part of the game, with a scene of its own
class Chapter
{
public:
	virtual ~Chapter() = default;
	virtual void OnUpdate(float dt) = 0;
	// Text and controls over the picture
	virtual void OnGui() {}
	virtual Pillar::SceneView GetView() const { return World.Camera.GetView(); }
	virtual const char* GetHint() const { return ""; }
	// Which way the light of the low sun goes, when the picture looks like a drawing. 0: as usual
	virtual glm::vec3 GetSunlight() const { return glm::vec3(0.0f); }
	// From 0 to 1, for the sounds in your head
	virtual float GetFear() const { return 0.0f; }

	// The view with everything that shakes it
	Pillar::SceneView Look() const
	{
		Pillar::SceneView view = GetView();
		const auto tremble = [&](float rate, float shift) { return std::sin(m_Seconds * rate + shift) * std::sin(m_Seconds * rate * 0.73f + shift * 2.1f); };
		const float strength = m_Shake * m_Shake;
		if (strength > 1e-4f)
			view.View = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(tremble(31.0f, 0.3f), tremble(37.0f, 1.7f), 0.0f) * strength * 0.12f), tremble(23.0f, 0.9f) * strength * 0.03f, glm::vec3(0.0f, 0.0f, 1.0f)) * view.View;
		return view;
	}
	// After every update: the ground shakes when she steps close by, and everything is heard from where the camera is.
	void Finish(float dt)
	{
		Stage& stage = *World.Level;
		const glm::mat4 fromView = glm::inverse(GetView().View);
		const glm::vec3 eye = fromView[3];
		m_Seconds += dt;
		m_Shake = std::max(m_Shake - dt * 1.4f, 0.0f);
		for (const Stage::Footfall& step : stage.Footfalls)
		{
			const float near = std::max(1.0f - glm::distance(step.Place, eye) / 30.0f, 0.0f);
			m_Shake = std::min(m_Shake + 0.75f * step.Weight * near * near, 1.0f);
		}
		if (stage.HasStreet)
			m_Evening.Update(dt, stage, eye, GetFear());
		stage.Sounds.Update(dt, eye, -glm::normalize(glm::vec3(fromView[2])));
	}

	struct
	{
		std::unique_ptr<Stage> Level = std::make_unique<Stage>();
		DemoCamera Camera;
	} World;

protected:
	// Turns the camera to look from one place to another.
	void LookFrom(const glm::vec3& eye, const glm::vec3& target)
	{
		const glm::vec3 way = glm::normalize(target - eye);
		World.Camera.Eye = eye;
		World.Camera.Yaw = std::atan2(way.x, -way.z);
		World.Camera.Pitch = std::asin(glm::clamp(way.y, -1.0f, 1.0f));
	}

private:
	Ambience m_Evening;
	float m_Shake = 0.0f, m_Seconds = 0.0f;
};

// Cameras that go along with somebody. Number keys pick one, and flying leaves it.
class Followers
{
public:
	struct Shot
	{
		const char* Name;
		glm::vec3 Eye, Target; // Seen from the ground below them, while they look along -Z
	};
	explicit Followers(std::vector<Shot> shots) : m_Shots(std::move(shots)) {}

	// Returns whether it has moved the camera.
	bool Update(DemoCamera& camera, const glm::vec3& place, const glm::vec3& forward, float dt)
	{
		for (int i = 0; i < static_cast<int>(m_Shots.size()); ++i)
			if (Keys::JustPressed(PIL_KEY_1 + i))
				m_Chosen = i, m_IsNew = true;
		for (const int key : { PIL_KEY_W, PIL_KEY_A, PIL_KEY_S, PIL_KEY_D })
			if (Keys::Down(key))
				m_Chosen = -1;
		if (camera.IsLooking())
			m_Chosen = -1;
		if (m_Chosen < 0)
			return false;
		// It follows softly, so that her steps don't shake the picture.
		const float share = m_IsNew ? 1.0f : 1.0f - std::exp(-dt * 2.5f);
		m_Place = glm::mix(m_Place, glm::vec3(place.x, 0.0f, place.z), share);
		m_Forward = glm::normalize(glm::mix(m_Forward, forward, share));
		m_IsNew = false;
		const glm::vec3 back = glm::normalize(glm::vec3(-m_Forward.x, 0.0f, -m_Forward.z)), right(back.z, 0.0f, -back.x);
		const auto toWorld = [&](const glm::vec3& p) { return m_Place + right * p.x + glm::vec3(0.0f, p.y, 0.0f) + back * p.z; };
		const glm::vec3 way = glm::normalize(toWorld(m_Shots[m_Chosen].Target) - toWorld(m_Shots[m_Chosen].Eye));
		camera.Eye = toWorld(m_Shots[m_Chosen].Eye);
		camera.Yaw = std::atan2(way.x, -way.z);
		camera.Pitch = std::asin(glm::clamp(way.y, -1.0f, 1.0f));
		return true;
	}
	void Choose(int shot) { m_Chosen = shot, m_IsNew = true; }

private:
	std::vector<Shot> m_Shots;
	int m_Chosen = -1;
	bool m_IsNew = true;
	glm::vec3 m_Place{ 0.0f }, m_Forward{ 0.0f, 0.0f, -1.0f };
};
