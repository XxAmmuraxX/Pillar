#include "BroodVoices.h"

#include <algorithm>
#include <cmath>

using namespace Pillar;

void MotherVoice::Wake(Stage& stage, MotherBody& body)
{
	m_Stage = &stage;
	m_Body = &body;
	body.Walk().OnStep = [this](const Footstep& step) {
		const bool isGiant = step.Foot == m_Body->Soles[0] || step.Foot == m_Body->Soles[1];
		m_Stage->Footfalls.push_back({ step.Point, isGiant ? 1.0f : 0.25f });
		const bool hunts = m_Mode == MotherMode::Hunt;
		if (isGiant)
		{
			m_Stage->Sounds.Play("mother_step_giant", step.Point, { hunts ? 1.0f : 0.85f, Pick(0.92f, 1.06f), 130.0f });
			if (m_Mode == MotherMode::Crawl)
				m_Stage->Sounds.Play("mother_drag", m_Body->GetPlace(), { 0.7f, Pick(0.9f, 1.05f), 60.0f });
		}
		else
			m_Stage->Sounds.Play("mother_step_thin", step.Point, { hunts ? 0.55f : 0.38f, Pick(0.85f, 1.15f), 55.0f });
	};
	for (const std::string& name : MotherBody::GetArmNames())
		if (name.rfind("Cradle", 0) != 0)
			body.Arm(name).OnTouch = [this](const HandTouch& touch) {
				if (m_NextTouch > 0.0f)
					return;
				m_NextTouch = 0.12f; // Two at the same moment are only louder.
				m_Stage->Sounds.Play("mother_touch", touch.Point, { 0.42f, Pick(0.85f, 1.2f), 26.0f });
			};
}

void MotherVoice::Say(const std::string& name, float volume, float reach)
{
	if (m_Talks > 1.0f)
		return;
	m_Stage->Sounds.Play(name, m_Body->GetFace(), { volume, Pick(0.94f, 1.05f), reach });
	m_Talks = 3.0f;
}

void MotherVoice::Update(float dt, const MotherMind& mind)
{
	if (!m_Body || !m_Body->Walker)
		return;
	for (float* wait : { &m_Talks, &m_Quiet, &m_NextTouch, &m_NextCreak, &m_NextBelly, &m_NextCall, &m_NextRoar })
		*wait -= dt;
	const MotherMode mode = mind.GetMode();
	const glm::vec3 face = m_Body->GetFace(), place = m_Body->GetPlace();
	if (const auto pane = mind.GetTap())
		m_Stage->Sounds.Play("window_tap", *pane, { 0.8f, Pick(0.9f, 1.1f), 40.0f });
	const bool hunts = mode == MotherMode::Hunt, calm = mode == MotherMode::Walk || mode == MotherMode::Rest || mode == MotherMode::Climb;
	if (mode != m_Mode && hunts)
		m_NextRoar = 0.0f;
	m_Mode = mode;

	// Her breath goes with her sides.
	const float before = m_Breath;
	m_Breath = m_Body->GetBreath();
	const float loud = 0.30f + 0.25f * std::min(m_Body->BreathDepth - 0.6f, 1.4f), quickly = std::clamp(m_Body->BreathsPerMinute / 9.0f, 0.9f, 1.5f);
	if (m_Quiet <= 0.0f && m_Breath < before)
		m_Stage->Sounds.Play("mother_breath_in", face, { loud, quickly, 34.0f });
	else if (m_Quiet <= 0.0f && before < 0.38f && m_Breath >= 0.38f)
		m_Stage->Sounds.Play("mother_breath_out", face, { loud * 1.15f, quickly, 38.0f });
	if (m_Quiet > 0.0f)
		return;

	if (hunts)
	{
		if (m_NextRoar < 0.0f)
		{
			m_NextRoar = Pick(5.5f, 9.0f);
			Say("mother_hunt", 1.0f, 220.0f);
		}
	}
	else if (calm || GivesBirth)
		m_Stage->Sounds.Keep(GivesBirth ? "mother_hum_birth" : "mother_hum", face, { Hum, 1.0f, GivesBirth ? 90.0f : 60.0f });

	// Joints like old trees
	const bool moves = glm::length(m_Body->Walk().Move) > 0.2f || m_Stage->Bodies.GetNeck(m_Body->Head).IsGliding;
	if (moves && m_NextCreak < 0.0f)
	{
		m_NextCreak = Pick(1.4f, 5.0f) * (hunts ? 0.5f : 1.0f);
		m_Stage->Sounds.Play("mother_creak", place + glm::vec3(Pick(-4.0f, 4.0f), Pick(-3.0f, 1.0f), Pick(-6.0f, 6.0f)), { 0.45f, Pick(0.8f, 1.1f), 48.0f });
	}
	if (m_NextBelly < 0.0f)
	{
		m_NextBelly = Pick(4.0f, 12.0f);
		m_Stage->Sounds.Play("mother_belly", place - glm::vec3(0.0f, 2.5f, 0.0f), { 0.5f, Pick(0.85f, 1.05f), 26.0f });
	}
	// She calls her children now and then.
	if (mode == MotherMode::Walk && m_NextCall < 0.0f)
	{
		m_NextCall = Pick(28.0f, 55.0f);
		Say("mother_call", 0.9f, 220.0f);
		m_Stage->MakeNoise(face, 200.0f, Noise::Kind::Voice, Noise::By::Mother);
	}
}

void ChildVoice::Wake(Stage& stage, ChildBody& body, uint32_t number)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Number = number;
	m_Luck.seed(9 + number * 17);
	m_Pitch = 1.0f / std::sqrt(std::max(body.GetSize(), 0.3f)); // Smaller ones have higher voices.
	body.Walk().OnStep = [this](const Footstep& step) {
		// The order in which it has got its legs: the thick one, and then a hand and a foot for each side
		const auto& soles = m_Body->Soles;
		const size_t foot = std::find(soles.begin(), soles.end(), step.Foot) - soles.begin();
		m_Stage->Footfalls.push_back({ step.Point, 0.03f });
		m_Stage->Sounds.Play(foot == 0 ? "child_step" : foot % 2 == 1 ? "child_tap" : "child_thin", step.Point, { foot == 0 ? 0.5f : 0.34f, Pick(0.88f, 1.15f) * m_Pitch, 26.0f });
		if (foot == 0)
			m_Stage->MakeNoise(step.Point, 8.0f, Noise::Kind::Step, Noise::By::Child);
	};
	for (const char* name : { "Hold", "Feel" })
		body.Arm(name).OnTouch = [this](const HandTouch& touch) {
			m_Stage->Sounds.Play("child_tap", touch.Point, { 0.22f, Pick(1.0f, 1.3f) * m_Pitch, 14.0f });
		};
}

void ChildVoice::Say(const std::string& name, float volume, float reach)
{
	if (m_Talks > 0.6f)
		return;
	m_Stage->Sounds.Play(name, m_Body->GetFace(), { volume, Pick(0.93f, 1.08f) * m_Pitch, reach });
	m_Talks = 1.6f;
}

void ChildVoice::Update(float dt, const ChildMind& mind)
{
	if (!m_Body || !m_Body->Walker)
		return;
	m_Talks -= dt;
	m_NextWord -= dt;
	const ChildMode mode = mind.GetMode();
	m_Stage->Sounds.Keep("child_breath", m_Body->GetFace(), { mode == ChildMode::Stares || mode == ChildMode::Creeps ? 0.42f : 0.28f, m_Pitch * (mode == ChildMode::Flees ? 1.3f : 1.0f), 11.0f }, m_Number);

	if (mode != m_Mode)
	{
		if (mode == ChildMode::Stares)
			Say("child_surprise", 0.7f);
		else if (mode == ChildMode::Flees)
			Say("child_cry", 1.0f, 90.0f);
		m_Mode = mode;
		m_NextWord = Pick(1.5f, 4.0f);
	}
	const bool isUpright = mind.IsUpright();
	if (m_WasUpright && !isUpright && mode == ChildMode::Stands)
	{
		m_Stage->Sounds.Play("child_fall", m_Body->GetPlace(), { 0.8f, m_Pitch, 45.0f });
		m_NextWord = 0.7f; // It has to tell somebody.
	}
	m_WasUpright = isUpright;

	if (m_NextWord > 0.0f)
		return;
	m_NextWord = Pick(3.0f, 9.0f);
	const float luck = Pick(0.0f, 1.0f);
	switch (mode)
	{
	case ChildMode::Plays:
		Say(luck < 0.55f ? "child_babble" : "child_giggle", 0.6f);
		break;
	case ChildMode::Stares: // Nothing at all, most of the time
		if (luck < 0.25f)
			Say("child_babble", 0.35f, 18.0f);
		break;
	case ChildMode::Creeps:
		if (luck < 0.35f)
			Say("child_giggle", 0.3f, 16.0f);
		break;
	case ChildMode::Flees:
		Say("child_cry", 1.0f, 90.0f);
		break;
	case ChildMode::Goes:
		if (luck < 0.5f)
			Say("child_babble", 0.5f, 30.0f);
		break;
	case ChildMode::Stands:
		Say(isUpright ? (luck < 0.6f ? "child_giggle" : "child_surprise") : (luck < 0.7f ? "child_whimper" : "child_babble"), 0.65f);
		break;
	}
}

void Ambience::Update(float dt, Stage& stage, const glm::vec3& ears, float fear)
{
	m_Fear += (fear - m_Fear) * (1.0f - std::exp(-dt * (fear > m_Fear ? 1.5f : 0.35f)));
	const bool isInside = stage.IsInside(ears);
	m_Inside += ((isInside ? 1.0f : 0.0f) - m_Inside) * (1.0f - std::exp(-dt * 2.5f));

	stage.Sounds.KeepInside("night_wind", 0.30f - 0.23f * m_Inside);
	stage.Sounds.KeepInside("drone_calm", 0.16f * (1.0f - m_Fear));
	if (m_Fear > 0.05f)
		stage.Sounds.KeepInside("drone_fear", 0.42f * m_Fear);
	if (m_Inside > 0.05f)
		stage.Sounds.KeepInside("house_hum", 0.20f * m_Inside);

	// Crickets in the gardens on both sides. They stop when somebody is hunted.
	if (m_Fear < 0.7f)
		for (int side = 0; side < 2; ++side)
			for (int garden = 0; garden < 2; ++garden)
			{
				const float z = (std::floor(ears.z / 29.0f) + garden) * 29.0f + side * 11.0f;
				const uint32_t number = static_cast<uint32_t>(side + 2 * (static_cast<int>(z / 29.0f + 100.0f)));
				stage.Sounds.Keep("crickets", { side ? 13.0f : -13.0f, 0.2f, z }, { 0.20f * (1.0f - m_Fear), 0.94f + 0.02f * static_cast<float>(number % 7), 30.0f }, number);
			}
	// The poles stand every 30 metres or so, and their wires never sleep.
	stage.Sounds.Keep("wires_hum", { 9.0f, 7.0f, ears.z }, { 0.16f, 1.0f, 16.0f });

	m_NextGroan -= dt;
	if (isInside && m_NextGroan < 0.0f)
	{
		m_NextGroan = std::uniform_real_distribution<float>(14.0f, 40.0f)(m_Luck);
		stage.Sounds.PlayInside("house_groan", 0.25f, 0.95f);
	}
}
