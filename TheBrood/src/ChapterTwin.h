#pragma once

#include "Chapter.h"
#include "MotherLog.h"
#include "MotherMind.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Brains/Brain.h"

#include <array>
#include <memory>

// Two of her walk down a street next to each other. One is worked out, as everywhere else in this demo: her body goes where
// the maths says. Her twin has weight in every bone and muscles in every joint, and falls over if she makes a mistake. What
// keeps her up is a brain that has practised with this body.
class ChapterTwin final : public Chapter
{
public:
	ChapterTwin()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet(s_Apart, 10.0f); // With room for somebody who staggers
		for (size_t i = 0; i < m_Both.size(); ++i)
		{
			Walker& her = m_Both[i];
			her.IsReady = her.Body.Load(stage.Level, { GetLane(i), 0.0f, s_Begin });
			if (!her.IsReady)
				return;
			i == 0 ? her.Body.Wake() : her.Body.WakeWithMuscles();
			her.Mind.Wake(stage, her.Body);
			her.Voice.Wake(stage, her.Body);
		}
		m_Learned = GetMuscles().BrainID;
		if (const char* file = std::getenv("BROOD_BRAIN")) // One that is still in training
			m_Mind = Pillar::Brain::Load(file);
		if (const char* file = std::getenv("BROOD_SAVE_LEGS"))
			m_Both[1].Body.SaveLegs(file);
		m_Cameras.Choose(0);
	}
	glm::vec3 GetSunlight() const override { return { 0.30f, -0.42f, 0.85f }; }
	int GetNext() const override { return m_Time > 5.0f && m_Dark >= 1.0f ? 8 : -1; }

	void OnUpdate(float dt) override
	{
		if (!m_Both[1].IsReady)
			return;
		Stage& stage = *World.Level;
		m_Time += dt;
		if (Keys::JustPressed(PIL_KEY_SPACE))
			m_IsGoing = !m_IsGoing;
		if (Keys::JustPressed(PIL_KEY_B))
			Push();
		if (Keys::JustPressed(PIL_KEY_N))
			m_UsesBrain = !m_UsesBrain;
		if (Keys::JustPressed(PIL_KEY_H))
			m_Both[0].Mind.Heft = m_Both[0].Mind.Heft > 0.0f ? 0.0f : 1.0f;
		auto& muscles = GetMuscles();
		muscles.BrainID = m_UsesBrain ? m_Learned : Pillar::AssetID();
		muscles.Mind = m_UsesBrain ? m_Mind : nullptr;

		// At the end of the street, or with R, it begins again.
		m_LiesFor = m_Both[1].IsDown ? m_LiesFor + dt : 0.0f; // Twenty tons don't always get up again.
		m_Again = m_Again || Keys::JustPressed(PIL_KEY_R) || m_LiesFor > 9.0f || std::max(m_Both[0].Body.GetPlace().z, m_Both[1].Body.GetPlace().z) < -112.0f;
		m_Dark = std::clamp(m_Dark + (m_Again ? dt : -dt) / 1.2f, 0.0f, 1.0f);
		stage.SetDarkness(Smooth(m_Dark));

		for (size_t i = 0; i < m_Both.size(); ++i)
		{
			Walker& her = m_Both[i];
			her.Mind.SpeedShare = m_Pace / 1.8f;
			if (m_IsGoing)
				her.Mind.GoTo({ GetLane(i), 0.0f, her.Body.GetPlace().z - 25.0f });
			else
				her.Mind.Stand();
			her.Mind.Update(dt);
			her.Body.Update(dt);
		}
		stage.Update(dt);
		for (Walker& her : m_Both)
		{
			her.Voice.Update(dt, her.Mind);
			her.Watch(stage, dt);
		}
		m_Logs[0].Write(dt, stage, m_Both[0].Body, m_Both[0].Mind);
		m_Logs[1].Write(dt, stage, m_Both[1].Body, m_Both[1].Mind);

		// They go along evenly, between the two.
		const glm::vec3 first = m_Both[0].Body.GetPlace() - stage.Creatures.GetState(m_Both[0].Body.Walker).Shift;
		if (!m_Cameras.Update(World.Camera, stage, { s_Apart * 0.5f, 0.0f, (first.z + m_Both[1].Body.GetPlace().z) * 0.5f }, { 0.0f, 0.0f, -1.0f }, dt))
			World.Camera.OnUpdate(dt);
	}

	void OnGui() override
	{
		if (!m_Both[1].IsReady)
			return;
		// Above each of them, so that nobody has to guess who is who
		const ImGuiViewport* window = ImGui::GetMainViewport();
		const glm::mat4 toPicture = GetView().GetViewProjection();
		for (const Walker& her : m_Both)
		{
			const glm::vec4 there = toPicture * glm::vec4(her.Body.GetPlace() + glm::vec3(0.0f, 7.4f, 0.0f), 1.0f);
			if (there.w > 1.0f)
				Write(ImGui::GetBackgroundDrawList(), GetName(her), { window->Pos.x + window->Size.x * (0.5f + 0.5f * there.x / there.w), window->Pos.y + window->Size.y * (0.5f - 0.5f * there.y / there.w) }, window->Size.y * 0.028f, 0.9f * (1.0f - m_Dark));
		}
		if (ImGui::BeginTable("Both", 3, ImGuiTableFlags_SizingFixedFit))
		{
			const auto row = [&](const char* what, const auto& tell) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(what);
				for (const Walker& her : m_Both)
				{
					ImGui::TableNextColumn();
					tell(her);
				}
			};
			row("", [&](const Walker& her) { ImGui::TextUnformatted(GetName(her)); });
			row("Walks", [](const Walker& her) { ImGui::Text("%.2f m/s", her.Speed); });
			row("Has walked", [](const Walker& her) { ImGui::Text("%.0f m", s_Begin - her.Body.GetPlace().z); });
			row("Sways", [](const Walker& her) { ImGui::Text("%.0f cm", her.Sway * 100.0f); });
			row("Leans", [](const Walker& her) { ImGui::Text("%.1f degrees", her.Lean); });
			row("Fell over", [](const Walker& her) { ImGui::Text(her.Falls == 1 ? "once" : "%d times", her.Falls); });
			ImGui::EndTable();
		}
		ImGui::SeparatorText("Both of them");
		ImGui::Checkbox("They walk (Space)", &m_IsGoing);
		ImGui::SliderFloat("Pace", &m_Pace, 0.4f, 1.4f, "%.1f m/s");
		ImGui::SliderFloat("How hard", &m_Shove, 1.0f, 12.0f, "%.1f m/s");
		if (ImGui::Button("Push both (B)"))
			Push();
		ImGui::SameLine();
		if (ImGui::Button("Begin again (R)"))
			m_Again = true;
		ImGui::SeparatorText("Worked out: her body goes where the maths says");
		ImGui::SliderFloat("Weight (H)", &m_Both[0].Mind.Heft, 0.0f, 3.0f, m_Both[0].Mind.Heft > 0.0f ? "%.1f" : "0: she glides");
		ImGui::SeparatorText("Real muscles: nothing else holds her up");
		ImGui::Checkbox("She uses what she has learned (N)", &m_UsesBrain);
		ImGui::SliderFloat("Strength", &GetMuscles().Strength, 0.2f, 2.0f, "%.1f");
		if (!World.Level->Creatures.GetState(m_Both[1].Body.Walker).HasBrain)
			ImGui::TextUnformatted(m_UsesBrain ? "There is no brain for her yet. See scripts/Train-Brain.cmd." : "Her muscles only follow the example now.");
	}
	const char* GetHint() const override { return "Space: stand still.  B: push both.  R: again\nN: her twin forgets what she has learned\nH: the weight of the other one\n1 to 7: go along with them"; }

private:
	struct Walker
	{
		MotherBody Body;
		MotherMind Mind;
		MotherVoice Voice;
		bool IsReady = false, IsDown = false;
		int Falls = 0;
		float Speed = 0.0f, Sway = 0.0f, Lean = 0.0f;
		glm::vec3 Before{ 0.0f };
		float Left = 0.0f, Right = 0.0f; // How far she has been to each side lately

		void Watch(Stage& stage, float dt)
		{
			const glm::vec3 place = Body.GetPlace(), up = glm::normalize(glm::vec3(stage.Level.ComputeWorldTransform(Body.Walker)[1]));
			if (dt <= 0.0f)
				return;
			if (glm::length(Before) > 0.0f)
				Speed += ((Before.z - place.z) / dt - Speed) * (1.0f - std::exp(-dt * 0.5f));
			else
				Left = Right = place.x;
			Before = place;
			const float forgets = 1.0f - std::exp(-dt * 0.15f), middle = (Left + Right) * 0.5f;
			Left = std::min(place.x, Left + (middle - Left) * forgets);
			Right = std::max(place.x, Right + (middle - Right) * forgets);
			Sway = Right - Left;
			Lean += (glm::degrees(std::acos(glm::clamp(up.y, -1.0f, 1.0f))) - Lean) * (1.0f - std::exp(-dt * 2.0f));
			const bool isDown = up.y < 0.6f || place.y < 5.0f;
			Falls += isDown && !IsDown;
			IsDown = isDown;
		}
	};
	const char* GetName(const Walker& her) const { return &her == &m_Both[0] ? "Worked out" : "Real muscles"; }
	// Seen from the front, the one that is worked out is on the left.
	static constexpr float GetLane(size_t i) { return i == 0 ? s_Apart : 0.0f; }
	Pillar::MuscleComponent& GetMuscles() { return m_Both[1].Body.Walker.GetComponent<Pillar::MuscleComponent>(); }

	// The same for both, to their left. There are the two huge limbs, and those are slow, so that is the hardest side. At 7 m/s
	// the twin falls over without what she has learned, and stays on her feet with it.
	void Push()
	{
		for (Walker& her : m_Both)
			World.Level->Push(her.Body.Walker, { -m_Shove, 0.0f, 0.0f });
	}

	static constexpr float s_Apart = 20.0f, s_Begin = 12.0f;
	std::array<Walker, 2> m_Both;
	std::array<MotherLog, 2> m_Logs{ MotherLog("BROOD_LOG"), MotherLog("BROOD_LOG2") };
	Followers m_Cameras{ {
		{ "In front of both", { 3.0f, 2.0f, -41.0f }, { 8.0f, 9.0f, 0.0f } },
		{ "From the side", { -19.0f, 3.0f, -20.0f }, { 1.0f, 8.0f, 2.0f } },
		{ "Between them", { 0.0f, 1.8f, -17.0f }, { 0.0f, 8.6f, 4.0f } },
		{ "The one that is worked out", { 3.0f, 1.8f, -22.0f }, { 10.0f, 8.4f, 0.0f } },
		{ "The one with muscles", { -4.0f, 1.8f, -23.0f }, { -10.0f, 8.4f, 0.0f } },
		{ "Behind both", { 0.0f, 2.4f, 34.0f }, { 0.0f, 8.5f, 0.0f } },
		{ "Above both", { 0.0f, 40.0f, 26.0f }, { 0.0f, 4.0f, -2.0f } },
	} };
	Pillar::AssetID m_Learned;
	std::shared_ptr<const Pillar::Brain> m_Mind;
	bool m_IsGoing = true, m_UsesBrain = true, m_Again = false;
	float m_Pace = 1.4f, m_Shove = 7.0f, m_Time = 0.0f, m_Dark = 1.0f, m_LiesFor = 0.0f;
};
