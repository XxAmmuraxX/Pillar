#include "ChildWill.h"

#include <algorithm>
#include <cmath>

using namespace Pillar;

const char* GetName(ChildWish wish)
{
	static const char* names[] = { "plays", "looks what that was", "mirrors you", "follows you", "copies you", "flees" };
	return names[static_cast<size_t>(wish)];
}

void ChildWill::Wake(Stage& stage, ChildBody& body, ChildMind& mind, ChildVoice& voice, uint32_t seed)
{
	m_Stage = &stage;
	m_Body = &body;
	m_Mind = &mind;
	m_Voice = &voice;
	m_Luck.seed(seed);
	m_Memory = Copycat(seed * 31u + 7u);
	m_Senses.Ability = { 20.0f, 1.25f, 2.6f, 0.6f, 5.0f, 1.2f };
}

void ChildWill::LiveIn(HouseBody& house, const HouseWays& ways)
{
	Ways = &ways.Get();
	WaysThroughDoors = &ways.GetThroughDoors();
	m_Mind->UseWays(Ways);
	House.Find = [&house](const glm::vec3& from, float reach, std::optional<bool> isOpen) {
		int nearest = -1;
		for (int i = 0; i < static_cast<int>(house.GetDoors().size()); ++i)
		{
			const HouseBody::Door& door = house.GetDoors()[i];
			if (const float away = glm::distance(door.Middle + glm::vec3(0.0f, 1.0f, 0.0f), from); door.Kind != HouseBody::DoorKind::Cupboard && away < reach && (!isOpen || door.IsOpen == *isOpen))
				reach = away, nearest = i;
		}
		return nearest;
	};
	House.GetHandle = [&house](int door) { return house.GetHandle(door); };
	House.GetFront = [&house](int door, const glm::vec3& from) {
		const HouseBody::Door& it = house.GetDoors()[door];
		return glm::dot(from - it.Middle, it.Normal) > 0.0f ? it.Front : it.Behind;
	};
	House.IsOpen = [&house](int door) { return house.GetDoors()[door].IsOpen; };
	House.Move = [&house](int door, bool open, float seconds) { house.Open(door, open, seconds); };
}

std::string ChildWill::Tell() const
{
	return m_Try ? std::string(GetName(m_Wish)) + ": " + GetName(m_Try->What) : GetName(m_Wish);
}

void ChildWill::Want(ChildWish wish, float seconds)
{
	if (m_Wish == ChildWish::Copies && wish != ChildWish::Copies)
	{
		m_Try.reset();
		m_Body->Arm("Hold").Mode = ArmMode::Feels;
	}
	m_Wish = wish;
	m_Time = 0.0f;
	m_Lasts = seconds;
	m_Done = 0;
	m_Next = 0.0f;
}

void ChildWill::ReadDiary(const You& you)
{
	if (!you.Diary)
		return;
	const glm::vec3 ears = m_Body->GetFace();
	for (; m_Read < you.Diary->size(); ++m_Read)
	{
		const Player::Note& note = (*you.Diary)[m_Read];
		static constexpr float reach[] = { 0.0f, 0.0f, 12.0f, 25.0f, 18.0f, 16.0f, 16.0f, 3.0f, 3.0f };
		const float far = std::max(reach[static_cast<size_t>(note.What)], 0.01f) * (m_Stage->Sounds.Between ? 1.0f - 0.4f * m_Stage->Sounds.Between(note.Place) : 1.0f);
		const float heard = std::clamp(1.0f - glm::distance(note.Place, ears) / far, 0.0f, 1.0f);
		m_Memory.Notice(note.What, m_Clock, std::min(m_Senses.GetSeen() * 2.5f, 1.0f), heard, note.Thing);
	}
}

void ChildWill::Update(float dt, const You& you)
{
	if (!m_Body || !m_Body->Walker)
		return;
	m_Time += dt;
	m_Clock += dt;
	m_NextCall -= dt;
	m_Shy = std::max(m_Shy - dt, 0.0f);
	const glm::vec3 eyes = m_Body->GetEyes(), place = m_Body->GetPlace(), way = you.Sight.Head - eyes;
	const float distance = glm::length(way);
	const auto isFree = [this](const glm::vec3& from, const glm::vec3& to) {
		const glm::vec3 along = glm::normalize(to - from);
		return !m_Stage->Physics.Raycast(from + along * 0.15f, to - along * 0.05f, Stage::GroundBit | Stage::LooseBit | HouseBody::DoorBit);
	};
	m_Senses.Look(dt, eyes, m_Body->GetGaze(), you.Sight, isFree, m_Body->GetEyesApart());
	m_Senses.Listen(m_Body->GetFace(), m_Stage->GetNoises(), m_Stage->Sounds.Between);
	ReadDiary(you);
	OpenWay(dt);
	const bool sees = m_Senses.GetTimeSince() < 0.3f;

	// How you hold yourself, for later
	const float ground = you.Sight.Feet.y;
	m_Seen.push_back({ m_Clock, you.Sight.Head.y - ground, you.Lean });
	while (m_Seen.size() > 2 && m_Seen.front().Time < m_Clock - 1.4f)
		m_Seen.pop_front();

	// A child is quickly frightened: by somebody who runs at it, or by a torch in its eyes that doesn't go away.
	const float comes = m_LastHead != glm::vec3(0.0f) && dt > 0.0f ? -glm::dot(you.Sight.Head - m_LastHead, way) / std::max(distance, 0.1f) / dt : 0.0f;
	m_LastHead = you.Sight.Head;
	const bool isWatched = distance < 30.0f && glm::dot(you.Gaze, -way) > 0.86f * distance && isFree(you.Sight.Head, eyes);
	const bool isDazzled = you.Sight.HasLight && isWatched && distance < 7.0f;
	m_Dazzled = std::clamp(m_Dazzled + (isDazzled ? dt : -2.0f * dt), 0.0f, 10.0f);
	m_Body->EyesOpen += ((isDazzled && m_Dazzled > 0.4f ? 0.62f : 1.0f) - m_Body->EyesOpen) * (1.0f - std::exp(-dt * 7.0f));
	if (m_Wish != ChildWish::Flees && sees && ((comes > 3.6f && distance < 4.5f) || m_Dazzled > 6.5f))
	{
		m_Mind->Watch(you.Sight.Head);
		m_Mind->SetMode(ChildMode::Flees);
		if (OnCall)
			OnCall(place);
		m_Dazzled = 0.0f;
		m_Shy = 14.0f; // It has to get over that before it comes back.
		Want(ChildWish::Flees, Pick(5.0f, 9.0f));
	}

	switch (m_Wish)
	{
	case ChildWish::Plays:
		m_Mind->SetMode(ChildMode::Plays);
		m_Mind->Hold({});
		if (sees && m_Senses.GetCertainty() > 0.5f && m_Shy <= 0.0f)
			Want(ChildWish::Mirrors, Pick(4.0f, 7.0f));
		else if (auto now = m_Memory.Next(m_Clock))
		{
			Want(ChildWish::Copies, 20.0f);
			m_Try = now;
		}
		else if (const auto noise = m_Senses.TakeNoise(); noise && noise->Loudness > 0.12f && m_Shy <= 0.0f)
		{
			m_Place = noise->Place;
			Want(ChildWish::Looks, 14.0f);
		}
		break;
	case ChildWish::Looks:
		m_Mind->GoTo(m_Place, 1.7f);
		if (sees && m_Senses.GetCertainty() > 0.4f)
			Want(ChildWish::Mirrors, Pick(4.0f, 7.0f));
		else if (m_Time > m_Lasts || (m_Mind->IsThere() && m_Time > 1.0f))
		{
			m_Mind->PlayAround(m_Place, 4.0f); // It likes it there.
			Want(ChildWish::Plays, 0.0f);
		}
		break;
	case ChildWish::Mirrors:
		m_Mind->SetMode(ChildMode::Stares);
		m_Mind->Watch(you.Sight.Head);
		m_Mind->Hold(ChildMind::Posture{ m_Seen.front().EyeHeight, -0.6f * m_Seen.front().Lean });
		// It wants to know what you feel like.
		if (distance < 2.6f)
		{
			auto& arm = m_Body->Arm("Feel");
			arm.Mode = ArmMode::Reaches;
			arm.Target = you.Sight.Chest - way / distance * 0.25f;
		}
		else
			m_Body->Arm("Feel").Mode = ArmMode::Feels;
		if (m_NextCall < 0.0f && distance < 5.0f)
		{
			m_NextCall = Pick(16.0f, 28.0f);
			m_Voice->Say("child_call", 0.9f, 80.0f);
			if (OnCall)
				OnCall(place);
		}
		if (!sees && m_Senses.GetTimeSince() > 2.5f)
		{
			m_Place = m_Senses.GetLastPlace().value_or(place);
			Want(ChildWish::Looks, 10.0f);
		}
		else if (m_Time > m_Lasts)
		{
			if (auto now = m_Memory.Next(m_Clock))
			{
				Want(ChildWish::Copies, 20.0f);
				m_Try = now;
			}
			else if (distance > 2.8f)
				Want(ChildWish::Follows, 0.0f);
			else if (const float mood = Pick(0.0f, 1.0f); mood < 0.30f) // What it wants most is to stand like you do.
			{
				Want(ChildWish::Copies, 20.0f);
				m_Try = Copycat::Try{ Deed::Rises, -1, 1, m_Memory.GetSkill(Deed::Rises), true };
			}
			else if (mood < 0.55f) // It has seen enough of you for a while.
			{
				m_Shy = Pick(4.0f, 9.0f);
				Want(ChildWish::Plays, 0.0f);
			}
			else
				Want(ChildWish::Mirrors, Pick(4.0f, 8.0f));
		}
		break;
	case ChildWish::Follows: // Red light, green light
		m_Mind->Watch(you.Sight.Head);
		m_Mind->Hold({});
		m_Mind->SetMode(isWatched ? ChildMode::Stares : ChildMode::Creeps);
		m_Mind->Energy = 2.1f;
		if (distance < 2.5f || m_Time > 25.0f)
			Want(ChildWish::Mirrors, Pick(5.0f, 9.0f));
		else if (m_Senses.GetTimeSince() > 3.5f)
		{
			m_Place = m_Senses.GetLastPlace().value_or(place);
			Want(ChildWish::Looks, 10.0f);
		}
		break;
	case ChildWish::Copies:
		Copy(dt, you);
		break;
	case ChildWish::Flees:
		m_Mind->Watch(you.Sight.Head);
		if (m_Time > m_Lasts)
		{
			m_Mind->PlayAround(m_Body->GetPlace(), 5.0f);
			Want(ChildWish::Plays, 0.0f);
		}
		break;
	}
	if (m_Wish != ChildWish::Follows)
		m_Mind->Energy = 1.0f;
	if (m_Wish != ChildWish::Mirrors)
		m_Body->Arm("Feel").Mode = ArmMode::Feels;
}

// A door that is shut on its way
void ChildWill::OpenWay(float dt)
{
	const bool knows = KnowsDoors() && House.Find;
	m_Mind->UseWays(knows && WaysThroughDoors ? WaysThroughDoors : Ways);
	const auto corner = m_Mind->GetNextCorner();
	const glm::vec3 place = m_Body->GetPlace();
	const int door = knows && corner ? House.Find(place, 2.0f * m_Body->GetSize() + 0.4f, {}) : -1;
	const glm::vec3 way = corner ? *corner - place : glm::vec3(0.0f);
	const bool isBefore = door >= 0 && !House.IsOpen(door) && glm::length(m_Body->Walk().Move) > 0.1f && glm::dot(glm::vec2(House.GetHandle(door).x - place.x, House.GetHandle(door).z - place.z), glm::vec2(way.x, way.z)) > 0.0f;
	if (!isBefore)
	{
		m_AtDoor = 0.0f;
		return;
	}
	// First it rattles at the handle.
	if (m_AtDoor == 0.0f)
		m_Stage->Sounds.Play("door_rattle", House.GetHandle(door), { 0.6f, 1.0f, 26.0f });
	if ((m_AtDoor += dt) > 0.7f)
	{
		House.Move(door, true, 1.4f);
		m_AtDoor = 0.0f;
	}
}

void ChildWill::Copy(float dt, const You& you)
{
	const bool sees = m_Senses.GetTimeSince() < 1.0f;
	const glm::vec3 place = m_Body->GetPlace(), ahead = m_Body->GetForward();
	const auto done = [&] { Want(sees ? ChildWish::Mirrors : ChildWish::Plays, Pick(3.0f, 6.0f)); };
	m_Next -= dt;
	m_Mind->Watch(sees ? std::optional(you.Sight.Head) : std::nullopt);
	switch (m_Try->What)
	{
	case Deed::Crouches:
		m_Mind->SetMode(ChildMode::Stares);
		m_Mind->Hold(ChildMind::Posture{ glm::mix(1.0f, 0.62f, m_Try->Skill), 0.0f });
		if (m_Time > 5.5f)
			done();
		break;
	case Deed::Rises:
		m_Mind->SetMode(ChildMode::Stands);
		if (m_Time > 13.0f && !m_Mind->IsUpright())
			done();
		break;
	case Deed::Jumps:
	case Deed::Coughs:
		m_Mind->SetMode(ChildMode::Stares);
		m_Mind->Hold({});
		if (m_Next < 0.0f)
		{
			if (m_Done++ >= m_Try->Times)
			{
				done();
				break;
			}
			m_Next = Pick(0.8f, 1.5f);
			if (m_Try->What == Deed::Coughs)
			{
				m_Voice->Say("child_cough", 0.55f + 0.4f * m_Try->Skill, 45.0f);
				m_Mind->Jerk(0.35f);
			}
			else
				m_Mind->Jerk(0.6f + m_Try->Skill);
		}
		break;
	case Deed::Runs:
		m_Mind->SetMode(ChildMode::Plays);
		if (m_Time > 5.0f)
			done();
		break;
	case Deed::OpensDoor:
	case Deed::ShutsDoor:
	{
		const bool opens = m_Try->What == Deed::OpensDoor;
		if (!House.Find || m_Time > 25.0f)
		{
			done();
			break;
		}
		// The one that it has seen you at. If that is done already, any other will do.
		int door = m_Try->Thing;
		if (door < 0 || House.IsOpen(door) == opens)
			m_Try->Thing = door = House.Find(place, 9.0f, !opens);
		if (door < 0)
		{
			done();
			break;
		}
		m_Mind->GoTo(House.GetFront(door, place), 1.6f);
		if (!m_Mind->IsThere())
			break;
		// Its hand looks for the handle, and slips off, and tries again.
		m_Mind->SetMode(ChildMode::Stares);
		m_Mind->Watch(House.GetHandle(door));
		auto& hand = m_Body->Arm("Hold");
		hand.Mode = ArmMode::Reaches;
		hand.Target = House.GetHandle(door);
		if (m_Next < -1.0f)
			m_Next = 1.0f;
		if (m_Next < 0.0f)
		{
			m_Next = Pick(0.9f, 1.6f);
			const uint32_t needs = 1 + static_cast<uint32_t>((1.0f - m_Try->Skill) * 4.0f);
			m_Stage->Sounds.Play("door_rattle", House.GetHandle(door), { 0.6f, 1.0f, 26.0f });
			if (++m_Done < needs)
				break;
			if (m_Try->Skill > 0.42f || Pick(0.0f, 1.0f) < m_Try->Skill)
				House.Move(door, opens, 1.0f + 1.6f * (1.0f - m_Try->Skill));
			else
				m_Voice->Say("child_whimper", 0.6f);
			done();
		}
		break;
	}
	case Deed::LightOn:
	case Deed::LightOff:
	{
		// It has no torch. But it can hold its hand like that.
		m_Mind->SetMode(ChildMode::Stares);
		m_Mind->Hold({});
		auto& hand = m_Body->Arm("Hold");
		const glm::vec3 at = place + ahead * (1.5f * m_Body->GetSize()) + glm::vec3(0.0f, 0.5f * m_Body->GetSize(), 0.0f);
		hand.Mode = ArmMode::Reaches;
		hand.Target = at + (sees ? glm::normalize(you.Sight.Head - at) * 0.3f : glm::vec3(0.0f)) + glm::vec3(0.0f, 0.12f * std::sin(m_Time * 2.1f), 0.0f);
		if (m_Time > 5.0f)
			done();
		break;
	}
	default:
		done();
		break;
	}
}
