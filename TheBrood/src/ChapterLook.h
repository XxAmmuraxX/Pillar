#pragma once

#include "Chapter.h"
#include "MotherLog.h"
#include "MotherMind.h"

// You stand on the pavement. She comes along, notices you, and brings her face close to yours. Then something behind a
// window interests her more. She looks in for a while, and turns her head upside down.
class ChapterLook final : public Chapter
{
public:
	ChapterLook()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, -78.0f }, glm::radians(180.0f)))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
		}
		if (const Stage::Pane* pane = stage.FindPane({ -12.85f, 4.45f, -40.05f })) // On the upper floor of the fourth house
		{
			m_Window.Place = pane->Place;
			stage.LightWindow(*pane);
		}
		m_Window.Aside = 5.0f;
		LookFrom(s_You, { -1.0f, 6.0f, -50.0f });
	}

	// From the front, so that her face isn't in the dark
	glm::vec3 GetSunlight() const override { return { 0.72f, -0.34f, -0.50f }; }

	void OnUpdate(float dt) override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		if (glm::length(m_Window.Roof) == 0.0f) // The physics knows the houses from the second picture on.
			if (const auto roof = stage.Physics.Raycast({ -13.4f, 14.0f, -42.6f }, { -13.4f, 3.0f, -42.6f }, Stage::GroundBit))
				m_Window.Roof = roof.Point;

		m_Time += dt;
		const glm::vec3 you = World.Camera.Eye, place = m_Mother.GetPlace();
		switch (m_Part)
		{
		case Part::Comes:
			m_Mind.GoTo({ 0.0f, 0.0f, you.z - 14.0f });
			if (place.z > you.z - 29.0f)
			{
				m_Voice.Say("mother_notice");
				Next(Part::Notices);
			}
			break;
		case Part::Notices: // Everything stops, but for her head. It turns, and is still again.
			m_Mind.Stand();
			m_Mind.LookAt(you);
			if (m_Time > 4.5f)
			{
				m_Voice.Say("mother_curious");
				Next(Part::Approaches);
			}
			break;
		case Part::Approaches:
			m_Mind.SetMode(MotherMode::Investigate);
			m_Mind.LookClosely(you, 3.0f);
			m_Mother.MouthOpen = 0.16f * Smooth((m_Mind.GetCloseTime() - 2.0f) / 3.0f);
			if (m_Mind.GetCloseTime() > 15.0f)
				Next(Part::Leaves);
			break;
		case Part::Leaves:
			m_Mind.Stand();
			m_Mind.LookAt(m_Window.Place);
			m_Mother.MouthOpen *= std::exp(-dt);
			StepAside(dt);
			if (m_Time > 3.0f)
			{
				m_Mind.LookInto(m_Window);
				Next(Part::Window);
			}
			break;
		case Part::Window:
			StepAside(dt);
			if (m_Mind.GetCloseTime() > 15.0f)
			{
				m_Voice.Hush(5.0f);
				Next(Part::Caught);
			}
			break;
		case Part::Caught: // She has known all along that you are there.
			m_Mind.PoseHead({ -9.0f, 5.3f, -37.6f }, you, 0.35f);
			if (m_Time > 9.0f)
			{
				m_Mind.LookAhead();
				m_Mind.SetMode(MotherMode::Walk);
				m_Mind.GoTo({ 0.0f, 0.0f, -82.0f });
				Next(Part::Goes);
			}
			break;
		case Part::Goes:
			if (place.z < -78.0f)
				Next(Part::Comes);
			break;
		}

		// Your head follows hers by itself, until you look around on your own.
		m_LooksYourself = m_LooksYourself || World.Camera.IsLooking();
		World.Camera.OnUpdate(dt);
		// When she has caught you, you can't look at anything but her face.
		const float narrow = m_Part == Part::Caught && !m_LooksYourself ? Smooth((m_Time - 1.5f) / 7.0f) : 0.0f;
		World.Camera.FieldOfView += (60.0f - 38.0f * narrow - World.Camera.FieldOfView) * (1.0f - std::exp(-dt * (narrow > 0.0f ? 6.0f : 1.5f)));
		if (!m_LooksYourself)
		{
			const glm::vec3 face = m_Mother.GetFace();
			glm::vec3 target = glm::mix(face, place, 0.15f * glm::smoothstep(6.0f, 20.0f, glm::distance(face, you)));
			if (m_Part == Part::Window || m_Part == Part::Leaves || m_Part == Part::Caught)
				target = glm::mix(glm::vec3(-4.5f, 6.6f, -41.0f), face, narrow);
			const float share = 1.0f - std::exp(-dt * (narrow > 0.0f ? 5.0f : 1.6f));
			m_Target = m_Time > 0.0f && glm::length(m_Target) > 0.0f ? glm::mix(m_Target, target, share) : target;
			LookFrom(World.Camera.Eye, m_Target);
		}
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		stage.Update(dt);
		m_Voice.Update(dt, m_Mind);
		m_Log.Write(dt, stage, m_Mother, m_Mind);
	}

	void OnGui() override
	{
		static const char* parts[] = { "She comes along.", "She has noticed you.", "She wants to see you properly.", "Something else is more interesting.", "She looks in.", "She has known all along that you are there.", "She goes on." };
		ImGui::TextUnformatted(parts[static_cast<size_t>(m_Part)]);
	}
	const char* GetHint() const override { return "Right mouse button: look around yourself, with W A S D Q E you fly. She always finds you.\nP: like the drawing or plain"; }

private:
	enum class Part { Comes, Notices, Approaches, Leaves, Window, Caught, Goes };
	void Next(Part part)
	{
		m_Part = part;
		m_Time = 0.0f;
	}

	// While she is busy with the window, you go to the edge of the road, where you can see all of her.
	void StepAside(float dt)
	{
		if (m_LooksYourself)
			return;
		glm::vec3 way = s_Aside - World.Camera.Eye;
		way.y = 0.0f;
		const float distance = glm::length(way), speed = std::min(1.3f, distance * 1.5f);
		if (distance < 0.01f)
			return;
		World.Camera.Eye += way / distance * speed * dt;
		m_Steps += dt * speed * 1.1f;
		World.Camera.Eye.y = 1.65f + 0.03f * std::min(speed, 1.0f) * std::sin(m_Steps * glm::two_pi<float>());
	}

	static constexpr glm::vec3 s_You{ 1.4f, 1.65f, -25.0f }, s_Aside{ 6.8f, 1.65f, -24.0f };
	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	MotherLog m_Log;
	MotherMind::Window m_Window;
	Part m_Part = Part::Comes;
	float m_Time = 0.0f, m_Steps = 0.0f;
	bool m_LooksYourself = false;
	glm::vec3 m_Target{ 0.0f };
};
