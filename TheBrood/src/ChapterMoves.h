#pragma once

#include "Chapter.h"
#include "ChildMind.h"
#include "MotherLog.h"
#include "MotherMind.h"

#include "Pillar/ECS/Components/Creatures/BodyPartComponents.h"

#include <array>
#include <memory>
#include <vector>

// You tell her where to go, how to move and what to look at. How she does it is up to her: no part of it is an animation.
class ChapterMoves final : public Chapter
{
public:
	ChapterMoves()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		if (m_Mother.Load(stage.Level, { 0.0f, 0.0f, 16.0f }))
		{
			m_Mother.Wake();
			m_Mind.Wake(stage, m_Mother);
			m_Voice.Wake(stage, m_Mother);
			for (const entt::entity soft : stage.Level.GetRegistry().view<Pillar::SoftComponent>())
				m_Soft.push_back({ Pillar::Entity(soft, &stage.Level), stage.Level.GetRegistry().get<Pillar::SoftComponent>(soft).Limit });
		}
		LookFrom({ 7.5f, 1.8f, -18.0f }, { 0.0f, 8.0f, 6.0f });
	}
	// From where she goes to, so that it falls on her face and on both of her sides
	glm::vec3 GetSunlight() const override { return { 0.30f, -0.42f, 0.85f }; }

	void OnUpdate(float dt) override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		// They go along evenly. So you see how her weight moves to and fro.
		const glm::vec3 below = m_Mother.GetPlace() - stage.Creatures.GetState(m_Mother.Walker).Shift - glm::vec3(0.0f, MotherBody::BuiltHeight * m_Mother.Walk().Height + 0.6f, 0.0f);
		if (!m_Cameras.Update(World.Camera, stage, below, m_Mother.GetForward(), dt))
			World.Camera.OnUpdate(dt);
		for (size_t i = 0; i < s_Modes.size(); ++i)
			if (Keys::JustPressed(PIL_KEY_F2 + static_cast<int>(i)))
				m_Mode = s_Modes[i].Mode;
		if (Keys::JustPressed(PIL_KEY_SPACE))
			m_Order = m_Order == Order::Stands ? Order::Strolls : Order::Stands;
		if (Keys::JustPressed(PIL_KEY_C))
			ShowChildren(!m_HasChildren);
		if (Keys::JustPressed(PIL_KEY_B))
			Push();
		if (Keys::JustPressed(PIL_KEY_H))
			m_Mind.Heft = m_Mind.Heft > 0.0f ? 0.0f : 1.0f;
		if (const auto click = Keys::Clicked())
			if (const auto hit = FindAt(*click, Stage::GroundBit))
			{
				m_Goal = glm::clamp(hit.Point, glm::vec3(-22.0f, 0.0f, -140.0f), glm::vec3(22.0f, 20.0f, 18.0f)); // The street ends there.
				m_Order = Order::Goes;
				if (m_Mode == MotherMode::Rest || m_Mode == MotherMode::Birth)
					m_Mode = MotherMode::Walk;
			}

		Go();
		Look();
		for (const auto& [part, limit] : m_Soft)
			Pillar::Entity(part).GetComponent<Pillar::SoftComponent>().Limit = m_Swings ? limit : 0.0f;
		m_Mind.Update(dt);
		m_Mother.Update(dt);
		for (const auto& child : m_Children)
		{
			child->Mind.PlayAround({ m_Mother.GetPlace().x, 0.0f, m_Mother.GetPlace().z }, 9.0f);
			child->Mind.Update(dt);
			child->Body.Update(dt);
		}
		stage.Update(dt);
		m_Voice.Update(dt, m_Mind);
		for (const auto& child : m_Children)
			child->Voice.Update(dt, child->Mind);
		m_Log.Write(dt, stage, m_Mother, m_Mind);
	}

	void OnGui() override
	{
		if (!m_Mother)
			return;
		Stage& stage = *World.Level;
		ImGui::SeparatorText("How she moves");
		for (size_t i = 0; i < s_Modes.size(); ++i)
		{
			if (i % 4 != 0)
				ImGui::SameLine();
			if (ImGui::RadioButton(s_Modes[i].Name, m_Mode == s_Modes[i].Mode))
				m_Mode = s_Modes[i].Mode;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("F%d: %s", static_cast<int>(i) + 2, s_Modes[i].What);
		}
		ImGui::SliderFloat("Pace", &m_Mind.SpeedShare, 0.3f, 2.0f, "%.1f");
		ImGui::SliderFloat("Weight (H)", &m_Mind.Heft, 0.0f, 3.0f, m_Mind.Heft > 0.0f ? "%.1f" : "0: she glides");
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("How much of her weight shows in her steps. 0: her body glides along, whatever her feet do.\n1: she leans over the limbs that carry her, and every step pushes her on. H switches it on and off.");

		ImGui::SeparatorText("Where she goes. Click on the road or on a roof");
		int order = static_cast<int>(m_Order);
		ImGui::RadioButton("Up and down the street", &order, static_cast<int>(Order::Strolls));
		ImGui::SameLine();
		ImGui::RadioButton("There", &order, static_cast<int>(Order::Goes));
		ImGui::SameLine();
		ImGui::RadioButton("Nowhere", &order, static_cast<int>(Order::Stands));
		m_Order = static_cast<Order>(order);

		ImGui::SeparatorText("Her head");
		int looks = static_cast<int>(m_Looks);
		ImGui::RadioButton("As she likes", &looks, static_cast<int>(Looks::AsSheLikes));
		ImGui::SameLine();
		ImGui::RadioButton("At you", &looks, static_cast<int>(Looks::AtYou));
		ImGui::SameLine();
		ImGui::RadioButton("At the mouse pointer", &looks, static_cast<int>(Looks::AtPointer));
		m_Looks = static_cast<Looks>(looks);
		ImGui::SliderFloat("Turned", &m_Turned, -180.0f, 180.0f, "%.0f degrees");
		ImGui::Checkbox("Stays still while her body moves", &m_Mind.HoldsHeadStill);

		ImGui::SeparatorText("The rest of her");
		ImGui::Checkbox("Her arms feel around", &m_Mind.FeelsAround);
		ImGui::SameLine();
		ImGui::Checkbox("Soft parts swing", &m_Swings);
		if (ImGui::Button("Push her (B)"))
			Push();
		ImGui::SameLine();
		bool hasChildren = m_HasChildren;
		if (ImGui::Checkbox("Two of her children play around her", &hasChildren))
			ShowChildren(hasChildren);

		const auto state = stage.Creatures.GetState(m_Mother.Walker);
		ImGui::Separator();
		if (m_Mode == MotherMode::Birth && m_Mind.GetMode() != MotherMode::Birth)
			ImGui::TextUnformatted("She goes to where all of her limbs find a roof.");
		else
			ImGui::Text("%u of %u feet have a firm place, her head %s", state.Planted, state.Legs, stage.Bodies.GetNeck(m_Mother.Head).IsGliding ? "is on its way" : "is perfectly still");
	}
	const char* GetHint() const override { return "F2 to F8: how she moves.  Space: stand still.  H: her weight on and off.  B: push her.  C: children.  1 to 7: go along with her"; }

	void AddToXRay(XRay& xray) const override
	{
		glm::vec3 goal = m_Goal;
		if (m_Mode == MotherMode::Birth && m_Mind.GetGoal())
			goal = { m_Mind.GetGoal()->x, 0.0f, m_Mind.GetGoal()->z };
		else if (m_Mode == MotherMode::Birth || m_Order != Order::Goes)
			return;
		const glm::vec3 place = m_Mother.GetPlace();
		xray.AddDashes({ place.x, goal.y + 0.1f, place.z }, goal + glm::vec3(0.0f, 0.1f, 0.0f), XRay::Goes, 0.4f);
		xray.AddDot(goal, XRay::Goes, 14.0f);
	}

private:
	struct Mode
	{
		MotherMode Mode;
		const char *Name, *What;
	};
	static constexpr std::array<Mode, 7> s_Modes{ { { MotherMode::Walk, "Walk", "slow and upright" },
		                                            { MotherMode::Crawl, "Crawl", "her belly nearly touches the ground" },
		                                            { MotherMode::Climb, "Climb", "careful high steps, over cars and houses" },
		                                            { MotherMode::Hunt, "Hunt", "low, and terribly fast" },
		                                            { MotherMode::Investigate, "Look closely", "lowers her head to what you have clicked on, or to you" },
		                                            { MotherMode::Rest, "Rest", "folds her limbs around herself, like something that grew there" },
		                                            { MotherMode::Birth, "Hang", "between the houses. First she goes to where all of her limbs find a roof" } } };

	// Away from the camera, as if a truck had hit her
	void Push()
	{
		const glm::vec3 eye = glm::inverse(GetView().View)[3], way = m_Mother.GetPlace() - eye;
		World.Level->Push(m_Mother.Walker, glm::normalize(glm::vec3(way.x, 0.0f, way.z)) * 7.0f + glm::vec3(0.0f, -1.5f, 0.0f));
	}

	// Where she goes
	void Go()
	{
		const glm::vec3 place = m_Mother.GetPlace();
		if (m_Mode == MotherMode::Investigate)
		{
			m_Mind.SetMode(m_Mode);
			m_Mind.LookClosely(m_Order == Order::Goes ? m_Goal + glm::vec3(0.0f, 0.6f, 0.0f) : World.Camera.Eye, 3.0f);
			return;
		}
		if (m_Mode == MotherMode::Birth)
		{
			m_Mind.HangUp();
			return;
		}
		// Over a house she takes other steps by herself.
		const bool isHigh = m_Order == Order::Goes && (m_Goal.y > 1.2f || std::abs(place.x) > 9.0f);
		m_Mind.SetMode(m_Mode == MotherMode::Walk && isHigh ? MotherMode::Climb : m_Mode);
		if (m_Order == Order::Stands || m_Mode == MotherMode::Rest)
			m_Mind.Stand();
		else if (m_Order == Order::Goes)
			m_Mind.GoTo(m_Goal);
		else // To the end of the street and back again
		{
			if (m_Goes > 0.0f ? place.z < -112.0f : place.z > 12.0f)
				m_Goes = -m_Goes;
			m_Mind.GoTo({ 0.0f, 0.0f, place.z - m_Goes * 25.0f });
		}
	}

	// What she looks at
	void Look()
	{
		if (m_Mode == MotherMode::Investigate)
			return;
		const float turned = glm::radians(m_Turned);
		if (m_Looks == Looks::AtPointer)
			if (const auto hit = FindAt(Keys::GetPointer(), 0xFFFF & ~Stage::MotherBit))
				m_LooksAt = hit.Point;
		if (m_Looks == Looks::AtYou)
			m_LooksAt = World.Camera.Eye;
		if (m_Looks != Looks::AsSheLikes)
			m_Mind.LookAt(m_LooksAt, 0.0f, 0.0f, turned);
		else if (std::abs(turned) > 0.01f)
			m_Mind.LookAt(m_Mother.GetPlace() + m_Mother.GetForward() * 60.0f - glm::vec3(0.0f, 6.0f, 0.0f), 0.0f, 0.0f, turned);
		else
			m_Mind.LookAhead();
	}

	void ShowChildren(bool shows)
	{
		m_HasChildren = shows;
		for (const auto& child : m_Children)
			World.Level->Level.DestroyEntity(child->Body.Root);
		m_Children.clear();
		for (int i = 0; shows && i < 2; ++i)
		{
			auto child = std::make_unique<Child>();
			const glm::vec3 place(i == 0 ? 6.0f : -6.0f, 0.0f, m_Mother.GetPlace().z - 14.0f);
			if (!child->Body.Load(World.Level->Level, place, 0.0f, i == 0 ? 1.0f : 0.78f))
				return;
			child->Body.Wake();
			child->Mind.Wake(*World.Level, child->Body, 11 + i);
			child->Voice.Wake(*World.Level, child->Body, i);
			m_Children.push_back(std::move(child));
		}
	}

	MotherBody m_Mother;
	MotherMind m_Mind;
	MotherVoice m_Voice;
	Followers m_Cameras{ {
		{ "Beside her", { -9.0f, 1.8f, -15.5f }, { -0.5f, 8.6f, 1.0f } },
		{ "Her other side", { 9.6f, 2.4f, -13.0f }, { 0.0f, 8.4f, 2.0f } },
		{ "Her belly", { -9.8f, 8.0f, -3.5f }, { -1.5f, 10.6f, 2.0f } },
		{ "Her face", { -3.5f, 11.0f, -19.0f }, { 0.0f, 11.3f, -9.0f } },
		{ "In front of her", { 3.0f, 1.7f, -26.0f }, { 0.0f, 9.0f, 0.0f } },
		{ "Behind her", { 5.0f, 1.8f, 27.0f }, { 0.0f, 8.5f, 0.0f } },
		{ "Above her", { -6.0f, 34.0f, 14.0f }, { 0.0f, 6.0f, -3.0f } },
	} };
	MotherMode m_Mode = MotherMode::Walk;
	enum class Order { Strolls, Goes, Stands } m_Order = Order::Strolls;
	enum class Looks { AsSheLikes, AtYou, AtPointer } m_Looks = Looks::AsSheLikes;
	glm::vec3 m_Goal{ 0.0f }, m_LooksAt{ 0.0f, 2.0f, -20.0f };
	float m_Goes = 1.0f, m_Turned = 0.0f;
	bool m_Swings = true, m_HasChildren = false;
	std::vector<std::pair<Pillar::Entity, float>> m_Soft; // And how far each of them swings
	struct Child
	{
		ChildBody Body;
		ChildMind Mind;
		ChildVoice Voice;
	};
	std::vector<std::unique_ptr<Child>> m_Children;
	MotherLog m_Log;
};
