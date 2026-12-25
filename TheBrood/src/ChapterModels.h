#pragma once

#include "Chapter.h"
#include "ChildBody.h"

// Shows her and one of her children from all sides, for looking at the models. They only breathe.
class ChapterModels final : public Chapter
{
public:
	ChapterModels()
	{
		Stage& stage = *World.Level;
		stage.LoadStreet();
		// Across the road and looking to the left, like in the drawing
		m_Mother.Load(stage.Level, glm::vec3(0.0f), glm::radians(90.0f));
		m_Child.Load(stage.Level, s_ChildPlace, glm::radians(90.0f));
		Look(0);
	}

	void OnUpdate(float dt) override
	{
		using namespace Pillar;
		for (int i = 0; i < 10; ++i)
			if (Keys::JustPressed(PIL_KEY_0 + i))
				Look((i + 9) % 10);
		if (Keys::JustPressed(PIL_KEY_C))
		{
			m_LooksAtChild = !m_LooksAtChild;
			Look(0);
		}
		if (Keys::JustPressed(PIL_KEY_H))
			World.Level->Street.ShowStreet(m_ShowStreet = !m_ShowStreet);
		for (BroodBody* body : { static_cast<BroodBody*>(&m_Mother), static_cast<BroodBody*>(&m_Child) })
		{
			body->MouthOpen += (float(Keys::Down(PIL_KEY_M)) - body->MouthOpen) * std::min(dt * 3.0f, 1.0f);
			body->EyesOpen += (float(!Keys::Down(PIL_KEY_B)) - body->EyesOpen) * std::min(dt * 5.0f, 1.0f);
		}
		World.Camera.OnUpdate(dt);
		m_Mother.Update(dt);
		m_Child.Update(dt);
		World.Level->Update(dt);
	}
	const char* GetHint() const override { return "C: mother or child.  0 to 9: other views.  Right mouse button + W A S D Q E: fly.  M: mouth, B: eyes\nL: ink lines, P and G: how it is printed, H: street"; }

private:
	void Look(int number)
	{
		struct Place { glm::vec3 Eye, At; };
		// As if she looked along -Z
		static const Place places[] = {
			{ { -34.0f, 3.6f, 0.0f }, { 0.0f, 8.6f, 0.0f } }, { { -2.2f, 10.8f, -19.0f }, { 0.0f, 11.2f, -9.8f } }, { { -17.0f, 10.5f, 2.0f }, { 0.0f, 11.6f, 3.4f } },
			{ { 34.0f, 12.0f, -14.0f }, { 0.0f, 8.8f, 1.0f } }, { { -10.5f, 2.6f, -12.0f }, { -4.9f, 1.4f, -7.2f } }, { { -13.0f, 3.2f, 3.0f }, { -4.4f, 2.4f, 7.8f } },
			{ { 17.0f, 16.0f, -3.0f }, { 0.0f, 12.8f, 2.4f } }, { { -22.0f, 8.0f, -26.0f }, { 0.0f, 9.0f, 0.0f } }, { { -9.5f, 11.8f, -13.5f }, { 0.0f, 12.0f, -8.0f } },
			{ { -1.2f, 10.9f, -14.6f }, { 0.0f, 10.8f, -10.8f } },
		};
		static const Place childPlaces[] = {
			{ { -1.8f, 1.5f, -5.2f }, { 0.0f, 1.35f, 0.0f } }, { { -5.2f, 1.6f, 0.0f }, { 0.0f, 1.35f, 0.0f } }, { { 5.2f, 1.6f, -0.6f }, { 0.0f, 1.35f, 0.0f } },
			{ { 2.4f, 1.9f, 4.8f }, { 0.0f, 1.35f, 0.0f } }, { { 0.0f, 0.7f, -4.4f }, { 0.0f, 1.45f, 0.0f } }, { { -1.6f, 2.2f, -2.6f }, { 0.0f, 1.9f, -0.5f } },
			{ { -2.2f, 0.6f, -1.8f }, { -0.6f, 0.35f, -0.4f } }, { { 1.2f, 1.2f, -2.6f }, { 0.0f, 1.05f, -0.3f } }, { { -8.0f, 1.7f, -11.0f }, { 1.0f, 4.0f, 0.0f } },
			{ { -0.25f, 1.95f, -1.75f }, { 0.0f, 1.85f, -0.8f } },
		};
		const Place& place = m_LooksAtChild ? childPlaces[number] : places[number];
		const auto turned = [&](const glm::vec3& p) { return (m_LooksAtChild ? s_ChildPlace : glm::vec3(0.0f)) + glm::vec3(p.z, p.y, -p.x); };
		LookFrom(turned(place.Eye), turned(place.At));
	}

	MotherBody m_Mother;
	ChildBody m_Child;
	bool m_ShowStreet = true, m_LooksAtChild = false;
	static constexpr glm::vec3 s_ChildPlace{ -1.0f, 0.0f, 11.0f }; // Next to her huge hand
};
