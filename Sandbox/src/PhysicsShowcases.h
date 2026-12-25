#pragma once

#include "PhysicsStage.h"

#include <imgui.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>

// One scene of the physics demo that shows a single ability
class PhysicsShowcase
{
public:
	virtual ~PhysicsShowcase() = default;

	virtual void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) = 0;
	virtual void OnUpdate(PhysicsStage&, float /*time*/) {} // Before the physics
	virtual void OnPanel(PhysicsStage&) {}
	// A second world beside the first one, for comparing. It gets the same shots.
	virtual PhysicsStage* GetOther() { return nullptr; }
	virtual float GetOtherOffset() const { return 0.0f; }
};

// Balls of up to 400 metres per second against walls that are two centimetres thick
class ThinWallsShowcase final : public PhysicsShowcase
{
public:
	void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) override
	{
		using namespace Pillar;
		for (int lane = 0; lane < 5; ++lane)
		{
			const float z = GetZ(lane);
			Entity gun = stage.AddPicture(BuiltinAssets::Cylinder, stage.Materials.Metal, { Start - 1.0f, Height, z }, { 0.5f, 2.0f, 0.5f });
			PhysicsStage::Transform(gun).Rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
			stage.AddBox({ 0.02f, 2.4f, 2.6f }, { Wall, 1.2f, z }, stage.Materials.Glass);
			// The places where a ball is at the end of each step
			for (float x = Start; x < Wall + 12.0f; x += Speeds[lane] / 60.0f)
				stage.AddPicture(BuiltinAssets::Sphere, x < Wall ? stage.Materials.Colors[lane] : stage.Materials.Asleep, { x, Height, z }, glm::vec3(0.1f), false);
		}
		eye = { -6.0f, 12.0f, 23.0f };
		pitch = -0.4f;
	}

	void OnUpdate(PhysicsStage& stage, float time) override
	{
		m_Waiting -= time;
		if (m_Waiting <= 0.0f)
		{
			m_Waiting = 1.5f;
			for (int lane = 0; lane < 5; ++lane)
			{
				Pillar::Entity ball = stage.Shoot({ Start, Height, GetZ(lane) }, { Speeds[lane], 0.0f, 0.0f }, 0.3f, 2.0f);
				stage.Paint(ball, stage.Materials.Colors[lane]);
				stage.Things.back().Color = stage.Materials.Colors[lane];
				// It flies straight on until it hits something.
				ball.GetComponent<Pillar::Rigidbody3DComponent>().GravityScale = 0.0f;
				ball.AddComponent<Pillar::TouchComponent>().OnBegin = [&stage](const Pillar::Touch& touch)
				{
					Pillar::Entity(touch.Self, &stage.Scene).GetComponent<Pillar::Rigidbody3DComponent>().GravityScale = 1.0f;
				};
				++m_Shots;
			}
		}
		for (const PhysicsStage::Thing& thing : stage.Things)
			m_Through += PhysicsStage::Transform(thing.Object).Position.x > Wall + 0.3f && std::abs(PhysicsStage::Transform(thing.Object).Position.z) < 7.5f;
	}

	void OnPanel(PhysicsStage&) override
	{
		ImGui::Text("The walls are 2 cm thick, and the balls fly at 25 to 400 m/s.\n"
			"A dot is where a ball is at the end of a step. The wall is\n"
			"between two dots, so the ball would simply jump over it.");
		ImGui::Text("Shots: %d.  Got through: %d", m_Shots, m_Through);
	}

private:
	static constexpr float Speeds[] = { 25.0f, 50.0f, 100.0f, 200.0f, 400.0f };
	static constexpr float Start = -11.0f, Wall = 6.1f, Height = 1.2f;
	static float GetZ(int lane) { return (2 - lane) * 3.0f; }

	float m_Waiting = 0.5f;
	int m_Shots = 0, m_Through = 0;
};

// Things that say what hit them and how hard, a button that knows what lies on it, and a plate that
// makes everything vanish
class TouchesShowcase final : public PhysicsShowcase
{
public:
	void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) override
	{
		using namespace Pillar;
		for (int step = 0; step < 6; ++step)
		{
			Entity stair = stage.AddBox({ 2.4f, 0.4f, 5.0f }, { -10.0f + step * 2.3f, 6.3f - step * 1.1f, -4.0f }, stage.Materials.Colors[4]);
			PhysicsStage::Transform(stair).Rotation = glm::angleAxis(glm::radians(-14.0f), glm::vec3(0.0f, 0.0f, 1.0f));
			stair.GetComponent<Collider3DComponent>().Friction = 0.1f;
		}
		for (const float side : { -1.0f, 1.0f })
			stage.AddBox({ 19.0f, 10.0f, 0.1f }, { -1.8f, 5.0f, -4.0f + side * 2.7f }, stage.Materials.Glass);
		Entity end = stage.AddBox({ 5.0f, 0.1f, 6.0f }, { 5.6f, 0.05f, -4.0f }, stage.Materials.Off);
		end.AddComponent<TouchComponent>().OnBegin = [this, &stage](const Touch& touch)
		{
			Entity thing(touch.Other, &stage.Scene);
			if (thing.HasComponent<Rigidbody3DComponent>())
			{
				stage.Remove(thing);
				++m_Vanished;
			}
		};

		// The button is a sensor: it notices the crate, but doesn't hold it up.
		m_Button = stage.AddBox({ 1.6f, 0.12f, 1.6f }, ButtonPlace, stage.Materials.Off);
		m_Button.GetComponent<Collider3DComponent>().IsSensor = true;
		m_Button.AddComponent<TouchComponent>();
		m_Crate = stage.Loosen(stage.AddBox(glm::vec3(1.0f), ButtonPlace + glm::vec3(0.0f, 3.0f, 0.0f), stage.Materials.Colors[1]));
		m_Gate = stage.AddBox({ 0.3f, 3.0f, 4.0f }, { 6.0f, 1.5f, 3.0f }, stage.Materials.Metal);
		m_Gate.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
		for (const float side : { -2.2f, 2.2f })
			stage.AddBox({ 0.4f, 6.4f, 0.4f }, { 6.0f, 3.2f, 3.0f + side }, stage.Materials.Colors[4]);
		eye = { -8.0f, 9.0f, 19.0f };
		pitch = -0.3f;
	}

	void OnUpdate(PhysicsStage& stage, float time) override
	{
		using namespace Pillar;
		m_Time += time;
		if (m_Time > m_NextDrop)
		{
			m_NextDrop += 0.4f;
			Entity thing = stage.AddShape({ stage.Random(-10.4f, -9.6f), 9.0f, stage.Random(-5.5f, -2.5f) });
			stage.Physics.SetLinearVelocity(thing, glm::vec3(2.2f, 0.0f, 0.0f));
			thing.GetComponent<Collider3DComponent>().Restitution = 0.35f;
			thing.GetComponent<Collider3DComponent>().Friction = 0.2f;
			thing.AddComponent<TouchComponent>().OnBegin = [this, &stage](const Touch& touch) { ShowHit(stage, touch); };
		}
		for (auto flash = m_Flashes.begin(); flash != m_Flashes.end();)
		{
			const bool isOver = m_Time > flash->second.Until, isThere = stage.Scene.GetRegistry().valid(flash->first);
			if (isOver && isThere)
				PhysicsStage::Paint(Entity(flash->first, &stage.Scene), flash->second.Color);
			flash = isOver || !isThere ? m_Flashes.erase(flash) : std::next(flash);
		}

		const bool isPressed = !m_Button.GetComponent<TouchComponent>().Touching.empty();
		stage.Paint(m_Button, isPressed ? stage.Materials.On : stage.Materials.Off);
		float& gate = PhysicsStage::Transform(m_Gate).Position.y;
		gate += std::clamp((isPressed ? 4.6f : 1.5f) - gate, -4.0f * time, 4.0f * time);
		// After a while the crate is picked up, or fetched if it was shot away.
		m_CrateTime += time;
		if (m_CrateTime > 9.0f)
		{
			m_CrateTime = 0.0f;
			PhysicsStage::Transform(m_Crate) = TransformComponent();
			PhysicsStage::Transform(m_Crate).Position = ButtonPlace + glm::vec3(0.0f, 6.0f, 0.0f);
			stage.Physics.SetLinearVelocity(m_Crate, glm::vec3(0.0f));
			stage.Physics.SetAngularVelocity(m_Crate, glm::vec3(0.0f));
		}
	}

	void OnPanel(PhysicsStage& stage) override
	{
		ImGui::Text("Things flash when they hit something: yellow for a tap, red for\n"
			"a hard hit. The red plate deletes what touches it. The gate is\n"
			"open while the crate lies on the button, even once it sleeps.");
		ImGui::Text("Hits: %d   Vanished: %d   Crate: %s", m_Hits, m_Vanished, stage.Physics.IsAwake(m_Crate) ? "awake" : "asleep");
		for (const std::string& line : m_Lines)
			ImGui::TextUnformatted(line.c_str());
	}

private:
	struct Glow
	{
		Pillar::AssetID Color;
		float Until;
	};

	void ShowHit(PhysicsStage& stage, const Pillar::Touch& touch)
	{
		if (touch.Speed < 0.8f || touch.IsSensor)
			return;
		++m_Hits;
		Pillar::Entity thing(touch.Self, &stage.Scene);
		const Pillar::AssetID color = thing.GetComponent<Pillar::MeshRendererComponent>().MaterialIDs[0];
		m_Flashes.try_emplace(touch.Self, Glow{ color, 0.0f }).first->second.Until = m_Time + 0.2f;
		PhysicsStage::Paint(thing, stage.Materials.Hits[touch.Speed > 6.0f ? 2 : touch.Speed > 3.0f ? 1 : 0]);
		char line[80];
		std::snprintf(line, sizeof(line), "%4.1f m/s, %6.0f kg m/s", touch.Speed, touch.Impulse);
		m_Lines.push_front(line);
		if (m_Lines.size() > 6)
			m_Lines.pop_back();
	}

	static constexpr glm::vec3 ButtonPlace{ 1.0f, 0.06f, 3.0f };

	Pillar::Entity m_Button, m_Crate, m_Gate;
	std::unordered_map<entt::entity, Glow> m_Flashes;
	std::deque<std::string> m_Lines;
	float m_Time = 0.0f, m_NextDrop = 0.0f, m_CrateTime = 0.0f;
	int m_Hits = 0, m_Vanished = 0;
};

// Laser beams that end at what they hit, and blasts that push what is near
class LinesShowcase final : public PhysicsShowcase
{
public:
	void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) override
	{
		using namespace Pillar;
		for (int i = 0; i < 90; ++i)
		{
			const float angle = i * 2.4f, away = 2.5f + std::sqrt(static_cast<float>(i)) * 0.95f;
			stage.Loosen(stage.AddBox(glm::vec3(0.8f), { std::cos(angle) * away, 0.4f + i % 3 * 0.01f, std::sin(angle) * away }, stage.Materials.Colors[i % 5]));
		}
		stage.Add(BuiltinAssets::Cylinder, stage.Materials.Metal, Collider3DComponent::Cylinder(0.5f, 1.0f), { 0.0f, 0.5f, 0.0f }, { 0.8f, 1.0f, 0.8f });
		for (Beam& beam : m_Beams)
		{
			beam.Line = stage.AddPicture(BuiltinAssets::Cube, stage.Materials.Beam, glm::vec3(0.0f), glm::vec3(1.0f), false);
			beam.End = stage.AddPicture(BuiltinAssets::Sphere, stage.Materials.Beam, glm::vec3(0.0f), glm::vec3(0.18f), false);
		}
		eye = { -7.0f, 11.0f, 18.0f };
		pitch = -0.52f;
	}

	void OnUpdate(PhysicsStage& stage, float time) override
	{
		m_Time += time;
		if (m_Time > m_NextBlast && !stage.Things.empty())
		{
			m_NextBlast = m_Time + 5.0f;
			const glm::vec3 place = PhysicsStage::Transform(stage.Things[static_cast<size_t>(stage.Random(0.0f, stage.Things.size() - 0.01f))].Object).Position;
			stage.Blast({ place.x, 0.1f, place.z }, 4.0f, 11.0f);
		}
		// The shots of the lines come before the physics, so they see the boxes where they are drawn.
		m_Hits = 0;
		for (int i = 0; i < 4; ++i)
		{
			const float angle = m_Time * 0.5f + i * glm::half_pi<float>();
			const glm::vec3 way(std::cos(angle), 0.0f, std::sin(angle)), from = glm::vec3(0.0f, 0.45f + i * 0.15f, 0.0f) + way * 0.45f;
			const Pillar::RaycastHit hit = stage.Physics.Raycast(from, from + way * Reach);
			const float length = hit ? hit.Distance : Reach;
			auto& line = PhysicsStage::Transform(m_Beams[i].Line);
			line.Position = from + way * length * 0.5f;
			line.Rotation = glm::angleAxis(-angle, glm::vec3(0.0f, 1.0f, 0.0f));
			line.Scale = { length, 0.05f, 0.05f };
			PhysicsStage::Transform(m_Beams[i].End).Position = from + way * length;
			m_Beams[i].End.GetComponent<Pillar::MeshRendererComponent>().Visible = static_cast<bool>(hit);
			m_Hits += static_cast<bool>(hit);
		}
	}

	void OnPanel(PhysicsStage&) override
	{
		ImGui::Text("Each beam asks in every picture: what does this line hit first?\n"
			"A blast asks: what is in this ball? It then kicks all of it.\n"
			"B sets one off where you look.");
		ImGui::Text("%d of 4 beams hit something", m_Hits);
	}

private:
	struct Beam
	{
		Pillar::Entity Line, End;
	};
	static constexpr float Reach = 25.0f;

	Beam m_Beams[4];
	float m_Time = 0.0f, m_NextBlast = 2.0f;
	int m_Hits = 0;
};

// The same towers twice, side by side: solved the usual way, and in small steps
class SmallStepsShowcase final : public PhysicsShowcase
{
public:
	static constexpr uint32_t Best = 5;

	void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) override
	{
		m_Other = std::make_unique<PhysicsStage>(stage.Materials, stage.Physics.GetGravity().y);
		for (PhysicsStage* world : { &stage, m_Other.get() })
		{
			for (int i = 0; i < 5; ++i)
				world->Loosen(world->AddBox(glm::vec3(1.0f), { -3.5f, 0.5f + i, 4.0f }, world->Materials.Colors[1]), 10.0f);
			world->Loosen(world->AddBox(glm::vec3(1.0f), { -3.5f, 5.5f, 4.0f }, world->Materials.Metal), 1000.0f);
			// Builders are never quite exact.
			for (int tower = 0; tower < 4; ++tower)
				for (int i = 0; i < 30; ++i)
				{
					const glm::vec3 place(-14.75f + tower * 4.5f + world->Random(-0.03f, 0.03f), 0.5f + i, -3.0f + world->Random(-0.03f, 0.03f));
					world->Loosen(world->AddBox(glm::vec3(1.0f), place, world->Materials.Colors[(tower + i / 5) % 4]));
				}
		}
		eye = { -10.25f, 17.0f, 42.0f }; // Looks straight at the second tower.
		pitch = -0.04f;
	}

	PhysicsStage* GetOther() override { return m_Other.get(); }
	float GetOtherOffset() const override { return 16.0f; }

	// The other world is not drawn. Its things are shown by pictures in this one.
	void OnUpdate(PhysicsStage& stage, float time) override
	{
		m_Time += time;
		m_Other->OnUpdate(time);
		std::unordered_map<entt::entity, Pillar::Entity> pictures;
		for (const PhysicsStage::Thing& thing : m_Other->Things)
		{
			const auto known = m_Pictures.find(thing.Object);
			const auto& mesh = thing.Object.GetComponent<Pillar::MeshRendererComponent>();
			Pillar::Entity picture = known != m_Pictures.end() ? known->second : stage.AddPicture(mesh.MeshID, mesh.MaterialIDs[0], glm::vec3(0.0f), glm::vec3(1.0f));
			PhysicsStage::Paint(picture, mesh.MaterialIDs[0]);
			PhysicsStage::Transform(picture) = PhysicsStage::Transform(thing.Object);
			PhysicsStage::Transform(picture).Position.x += GetOtherOffset();
			pictures.emplace(thing.Object, picture);
		}
		for (const auto& [thing, picture] : m_Pictures)
			if (pictures.find(thing) == pictures.end())
				stage.Scene.DestroyEntity(picture);
		m_Pictures = std::move(pictures);
	}

	void OnPanel(PhysicsStage& stage) override
	{
		ImGui::Text("Twice the same, down to the last crate. Left: the usual way.\n"
			"Right: %u small steps. The dark crate weighs 1,000 kg, and\n"
			"those below it 10 kg each. The towers are 30 high. Give them\n"
			"a minute, or shoot: every shot hits both sides.", m_Other->Physics.GetSmallSteps());
		m_Left = glm::mix(m_Left, stage.Physics.GetStats().StepMilliseconds, 0.05f);
		m_Right = glm::mix(m_Right, m_Other->Physics.GetStats().StepMilliseconds, 0.05f);
		ImGui::Text("After %.0f s: left %.2f ms, right %.2f ms", m_Time, m_Left, m_Right);
	}

private:
	std::unique_ptr<PhysicsStage> m_Other;
	std::unordered_map<entt::entity, Pillar::Entity> m_Pictures;
	float m_Time = 0.0f, m_Left = 0.0f, m_Right = 0.0f;
};

// So much work for the physics that it shows, unless it runs while the picture is drawn
class AlongsideShowcase final : public PhysicsShowcase
{
public:
	void Build(PhysicsStage& stage, glm::vec3& eye, float& pitch) override
	{
		using namespace Pillar;
		for (const float side : { -1.0f, 1.0f })
		{
			stage.AddBox({ 0.5f, 5.0f, 21.0f }, { side * 10.0f, 2.5f, 0.0f }, stage.Materials.Asleep);
			stage.AddBox({ 21.0f, 5.0f, 0.5f }, { 0.0f, 2.5f, side * 10.0f }, stage.Materials.Asleep);
		}
		stage.DropShapes(2000, 8.5f, 2.0f);
		// Two arms that keep everything moving
		for (int i = 0; i < 2; ++i)
		{
			Entity arm = stage.AddBox({ 17.0f, 0.8f, 0.6f }, { 0.0f, 0.8f + i * 1.8f, 0.0f }, stage.Materials.Metal);
			arm.AddComponent<Rigidbody3DComponent>(BodyType::Kinematic);
			stage.Physics.SetAngularVelocity(arm, { 0.0f, i ? -0.8f : 1.0f, 0.0f });
		}
		eye = { -9.0f, 18.0f, 24.0f };
		pitch = -0.62f;
	}

	void OnPanel(PhysicsStage& stage) override
	{
		const Pillar::PhysicsStats& stats = stage.Physics.GetStats();
		m_Frames[m_Next] = ImGui::GetIO().DeltaTime * 1000.0f;
		m_Held[m_Next] = stats.TotalMilliseconds;
		m_Next = (m_Next + 1) % Count;
		if (stats.Steps > 0)
			m_Step = glm::mix(m_Step, stats.StepMilliseconds / stats.Steps, 0.05f);

		ImGui::Text("Two arms stir 2,000 shapes. Press K and watch the lower line.");
		const auto plot = [&](const char* name, const float (&values)[Count], float most)
		{
			float sum = 0.0f, longest = 0.0f;
			for (const float value : values)
			{
				sum += value;
				longest = std::max(longest, value);
			}
			char text[64];
			std::snprintf(text, sizeof(text), "%.1f ms, longest %.1f", sum / Count, longest);
			ImGui::PlotLines(name, values, Count, m_Next, text, 0.0f, most, { 330.0f, 60.0f });
		};
		plot("Picture", m_Frames, 40.0f);
		plot("Held up by physics", m_Held, 20.0f);
		ImGui::Text("One step takes %.1f ms, %s", m_Step, stage.Physics.RunsAlongside() ? "while the picture is drawn." : "and the picture waits for it.");
	}

private:
	static constexpr int Count = 240;
	float m_Frames[Count] = {}, m_Held[Count] = {};
	float m_Step = 0.0f;
	int m_Next = 0;
};
