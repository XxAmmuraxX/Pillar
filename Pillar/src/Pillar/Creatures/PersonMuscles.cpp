#include "PersonMuscles.h"
#include "CreatureLegs.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"
#include "Pillar/ECS/Scene.h"

#include <algorithm>
#include <cmath>

namespace Pillar {

	namespace {

		constexpr float Gravity = 9.81f;
		constexpr float Reach = 0.5f;  // How far the brain can turn a joint away from the motion, in radians
		constexpr float Ahead = 0.08f; // Motors arrive late, so they get to know a little earlier where to go. In seconds
		constexpr float Jolt = 0.25f;   // Legs can't change the speed of everything by this much within a turn. Something else did it. In metres per second
		constexpr float Braking = 1.5f; // How quickly somebody slows down after a shove, in metres per second for each second
		constexpr uint32_t Hips = PersonBody::Hips, PartCount = PersonBody::PartCount;
		constexpr uint32_t Feet[2] = { PersonBody::FootL, PersonBody::FootR };

		bool IsHinge(uint32_t part) { return part == PersonBody::LowerArmL || part == PersonBody::LowerArmR || part == PersonBody::LowerLegL || part == PersonBody::LowerLegR; }

		// A turn as an axis times an angle, the short way round
		glm::vec3 ToVector(glm::quat turn)
		{
			if (turn.w < 0.0f)
				turn = -turn;
			const glm::vec3 axis(turn.x, turn.y, turn.z);
			const float length = glm::length(axis);
			return length > 1e-6f ? axis * (2.0f * std::atan2(length, turn.w) / length) : axis * 2.0f;
		}
		glm::quat ToTurn(const glm::vec3& vector)
		{
			const float angle = glm::length(vector);
			return angle > 1e-6f ? glm::angleAxis(angle, vector / angle) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
		}
		float AngleAround(const glm::quat& turn, const glm::vec3& axis)
		{
			return std::remainder(2.0f * std::atan2(glm::dot(glm::vec3(turn.x, turn.y, turn.z), axis), turn.w), glm::two_pi<float>());
		}
		// The way that somebody faces, without how they lean
		glm::vec3 LevelWay(const glm::quat& turn, const glm::vec3& up)
		{
			const glm::vec3 looks = turn * glm::vec3(0.0f, 0.0f, -1.0f), level = looks - up * glm::dot(looks, up);
			if (glm::length(level) > 0.3f)
				return glm::normalize(level);
			// Whoever lies on their back or face looks where their head or their feet point.
			const glm::vec3 head = turn * glm::vec3(0.0f, glm::dot(looks, up) > 0.0f ? -1.0f : 1.0f, 0.0f);
			return NormalOr(head - up * glm::dot(head, up), { 0.0f, 0.0f, -1.0f });
		}
		glm::quat BaseFor(const glm::vec3& way, const glm::vec3& up)
		{
			const glm::vec3 back = -way, right = glm::normalize(glm::cross(up, back));
			return glm::normalize(glm::quat_cast(glm::mat3(right, up, glm::cross(right, up))));
		}

	}

	// This has to fit what See writes and what Decide reads.
	BrainMirror PersonMuscles::GetMirror()
	{
		BrainMirror mirror;
		const auto same = [&](int count) { for (int i = 0; i < count; ++i) { mirror.InputFrom.push_back(static_cast<uint32_t>(mirror.InputFrom.size())); mirror.InputSign.push_back(1.0f); } };
		const auto signs = [&](std::initializer_list<float> values) { const size_t start = mirror.InputSign.size(); same(static_cast<int>(values.size())); std::copy(values.begin(), values.end(), mirror.InputSign.begin() + start); };
		for (int i = 0; i < 4; ++i)
			signs({ -1, 1, 1 }); // Ways: up and back of the hips, and how they should be
		same(2);
		signs({ -1, 1, 1 });  // Speed
		signs({ 1, -1, -1 }); // Spin. Seen in a mirror, only what turns around the axis to the right stays the same.
		signs({ -1, 1, -1 }); // Wishes
		signs({ -1, 1, 1 });  // Balance

		std::array<uint32_t, PartCount> starts{};
		uint32_t at = 0;
		for (uint32_t part = 1; part < PartCount; ++part)
		{
			starts[part] = at;
			at += IsHinge(part) ? 1 : 3;
		}
		const uint32_t before = static_cast<uint32_t>(mirror.InputFrom.size());
		for (uint32_t part = 1; part < PartCount; ++part)
			for (uint32_t k = 0; k < (IsHinge(part) ? 1u : 3u); ++k)
			{
				mirror.OutputFrom.push_back(starts[PersonBody::GetTwin(part)] + k);
				mirror.OutputSign.push_back(k == 0 ? 1.0f : -1.0f);
			}
		for (uint32_t kind = 0; kind < 5; ++kind)
			for (uint32_t i = 0; i < JointNumbers; ++i)
			{
				mirror.InputFrom.push_back(before + kind * JointNumbers + mirror.OutputFrom[i]);
				mirror.InputSign.push_back(mirror.OutputSign[i]);
			}
		const uint32_t feet = static_cast<uint32_t>(mirror.InputFrom.size());
		constexpr float each[9] = { -1, 1, 1, 1, 1, -1, 1, 1, 1 };
		for (uint32_t foot = 0; foot < 2; ++foot)
			for (uint32_t i = 0; i < 9; ++i)
			{
				mirror.InputFrom.push_back(feet + (1 - foot) * 9 + i);
				mirror.InputSign.push_back(each[i]);
			}
		return mirror;
	}

	namespace {

		// Every number comes from its place in the mirror. The list and the numbers can't be the same.
		void Mirror(const float* from, float* to, const std::vector<uint32_t>& places, const std::vector<float>& signs)
		{
			for (size_t i = 0; i < places.size(); ++i)
				to[i] = from[places[i]] * signs[i];
		}
		const BrainMirror& TheMirror()
		{
			static const BrainMirror mirror = PersonMuscles::GetMirror();
			return mirror;
		}

	}

	void PersonMuscles::Start(Scene& scene, const PersonBody& body, const PersonBody::Objects& objects, const Settings& settings)
	{
		m_Body = body;
		m_Objects = objects;
		m_Own.assign(objects.begin(), objects.end());
		m_Settings = settings;
		m_HasPose = m_HasMotion = false;
		m_IsFresh = true;
		for (Joint& joint : m_Joints)
			joint = {};
		Relax(scene, 1.0f);
	}

	void PersonMuscles::Relax(Scene& scene, float firmness)
	{
		entt::registry& registry = scene.GetRegistry();
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			auto* joint = registry.valid(m_Objects[i]) ? registry.try_get<JointComponent>(m_Objects[i]) : nullptr;
			if (!joint)
				continue;
			const float share = firmness * std::max(m_Settings.Strength, 0.0f);
			joint->Motor = share > 0.0f ? JointMotor::Holds : JointMotor::Off;
			joint->Strength = m_Body.Parts[i].Strength * share;
			joint->Stiffness = m_Body.Parts[i].Stiffness * share;
			joint->Brake = m_Body.Parts[i].Brake * share;
		}
	}

	void PersonMuscles::Forget(const PhysicsSystem& physics, const glm::vec3& speed)
	{
		const glm::vec3 up = NormalOr(-physics.GetGravity(), { 0.0f, 1.0f, 0.0f });
		const BodyPose hips = physics.GetPose(m_Objects[Hips]);
		m_Base = BaseFor(LevelWay(hips.Rotation * glm::conjugate(m_Body.Parts[Hips].Turn), up), up);
		m_IsFresh = true;
		m_HasMotion = false;
		const glm::vec3 asked = glm::conjugate(m_Base) * speed;
		m_Asked = { asked.x, asked.z };
		m_Turning = m_Yields = m_Freedom = 0.0f;
		m_Rescue = {};
		m_IsMirrored = m_Tips = false;
		m_Goes = m_Asked;
		m_SpeedBefore = speed;
		m_GroundSpeed = glm::vec3(0.0f);
		m_Judgement = {};
		for (Joint& joint : m_Joints)
			joint.Adds = glm::vec3(0.0f);
	}

	void PersonMuscles::Hit(PhysicsSystem& physics, uint32_t part, glm::vec3 impulse, const glm::vec3& point) const
	{
		constexpr float most = 8.0f; // How much faster one part gets, in metres per second
		const float whole = glm::length(impulse);
		if (!(whole > 1e-6f) || !std::isfinite(whole))
			return;
		for (uint32_t i = part;; i = m_Body.Parts[i].Parent)
		{
			const float left = glm::length(impulse), takes = std::min(left, most * m_Body.Parts[i].Mass);
			const glm::vec3 share = impulse * (takes / left);
			if (i == part)
				physics.AddImpulse(m_Objects[i], share, point);
			else
				physics.AddImpulse(m_Objects[i], share);
			impulse -= share;
			if (left - takes < whole * 1e-3f)
				return;
			if (i == Hips)
				break;
		}
		for (uint32_t i = 0; i < PartCount; ++i) // As hard as a car
			physics.AddImpulse(m_Objects[i], impulse * (m_Body.Parts[i].Mass / m_Body.Mass));
	}

	float PersonMuscles::GetMotionSpeed() const
	{
		if (m_Rescue.Share > 0.0f)
			return 0.0f;
		const float speed = glm::length(m_Asked);
		// To catch yourself, you have to lift your feet and be quick, however slowly you go.
		const float steps = m_Yields > 0.0f ? std::max(speed, 0.65f * std::sqrt(Gravity * m_Body.LegLength)) : speed;
		return m_Asked.y > 0.7f * speed ? -steps : steps;
	}

	void PersonMuscles::Launch(PhysicsSystem& physics, const glm::quat& base, const glm::vec3& speed, const glm::vec3* place) const
	{
		std::array<glm::quat, PartCount> turns;
		std::array<glm::vec3, PartCount> spins, speeds, places;
		places[Hips] = { 0.0f, m_Wanted.HipsHeight, 0.0f };
		turns[Hips] = m_Wanted.Turns[Hips];
		spins[Hips] = glm::vec3(0.0f);
		speeds[Hips] = glm::conjugate(base) * speed;
		for (uint32_t i = 0; i < PartCount; ++i)
		{
			const PersonBody::Part& part = m_Body.Parts[i];
			if (i > 0)
			{
				const uint32_t above = part.Parent;
				turns[i] = turns[above] * m_Wanted.Turns[i];
				spins[i] = spins[above] + turns[i] * (part.IsHinge ? part.Axis * m_Joints[i].WantedSpeed.x : glm::conjugate(part.Zero) * m_Joints[i].WantedSpeed);
				speeds[i] = speeds[above] + glm::cross(spins[above], turns[above] * part.Offset);
				places[i] = places[above] + turns[above] * part.Offset;
			}
			if (place)
				physics.SetPose(m_Objects[i], { *place + base * places[i], base * turns[i] });
			physics.SetLinearVelocity(m_Objects[i], base * (speeds[i] + glm::cross(spins[i], turns[i] * part.Middle)));
			physics.SetAngularVelocity(m_Objects[i], base * spins[i]);
		}
	}

	glm::vec3 PersonMuscles::ToNumbers(uint32_t part, const glm::quat& turn) const
	{
		const PersonBody::Part& it = m_Body.Parts[part];
		const glm::quat change = glm::conjugate(it.Rest) * turn;
		return it.IsHinge ? glm::vec3(AngleAround(change, it.Axis), 0.0f, 0.0f) : it.Zero * ToVector(change);
	}

	// Moves the end of each step to where it would be if the motion went the way that is asked for. Each foot
	// stays on its own side.
	void PersonMuscles::TurnSteps(PersonPose& pose) const
	{
		const float speed = glm::length(m_Asked), motion = GetMotionSpeed(), share = glm::smoothstep(0.05f, 0.3f, speed);
		const glm::vec2 way = motion < 0.0f ? -m_Asked : m_Asked;
		const float angle = speed > 1e-3f ? std::atan2(way.x, -way.y) * share : 0.0f;
		const float length = m_Yields > 0.0f ? speed / std::abs(motion) : 1.0f; // Of a step, compared to the motion
		if (std::abs(angle) < 0.02f && length > 0.99f)
			return;
		const float c = std::cos(angle), s = std::sin(angle);
		for (const uint32_t upper : { uint32_t(PersonBody::UpperLegL), uint32_t(PersonBody::UpperLegR) })
		{
			const PersonBody::Part& foot = m_Body.Parts[upper + 2];
			const glm::vec3 now = m_Body.GetFoot(pose, upper), rest = foot.Place - m_Body.Parts[Hips].Place;
			const glm::vec2 step = glm::vec2(now.x - rest.x, now.z - rest.z) * length;
			glm::vec3 there(rest.x + c * step.x - s * step.y, now.y, rest.z + s * step.x + c * step.y);
			const float side = rest.x < 0.0f ? -1.0f : 1.0f;
			there.x = side * std::max(there.x * side, std::min(now.x * side, 0.06f * m_Body.LegLength));
			m_Body.PutFoot(pose, upper, there);
			// Heel first only makes sense to the front.
			const glm::quat leg = pose.Turns[Hips] * pose.Turns[upper] * pose.Turns[upper + 1], turn = leg * pose.Turns[upper + 2];
			pose.Turns[upper + 2] = glm::normalize(glm::conjugate(leg) * glm::slerp(turn, glm::dot(turn, foot.Turn) < 0.0f ? -foot.Turn : foot.Turn, std::abs(s)));
		}
	}

	void PersonMuscles::BeginRescue(const glm::vec2& way)
	{
		m_Rescue = {};
		m_Rescue.Share = 1.0f;
		// To the side, the foot on that side has to go first, or the legs would get in each other's way. To the front and
		// the back it is the one that is behind.
		if (std::abs(way.x) > 0.5f * glm::length(way))
			m_Rescue.Foot = way.x > 0.0f ? 1 : 0;
		else
			m_Rescue.Foot = glm::dot(m_Feet[1].Aside - m_Feet[0].Aside, way) < 0.0f ? 1 : 0;
	}

	void PersonMuscles::BeginStep(const std::array<glm::vec2, 2>& aside)
	{
		m_Rescue = {};
		m_Rescue.Share = 1.0f;
		m_Rescue.Aside = aside;
		m_Rescue.Foot = glm::length(aside[1]) > glm::length(aside[0]) ? 1 : 0;
		m_Rescue.From = aside[m_Rescue.Foot];
		m_IsMirrored = m_Rescue.Foot == 1;
		m_HasPose = false; // The steps begin where the feet are, which is a jump and not a quick movement.
	}

	void PersonMuscles::TakeRescueSteps(PersonPose& pose, float seconds)
	{
		Rescue& it = m_Rescue;
		// Who crouches tips over faster, like a short pole, and takes quick, small steps. With one foot high up they would
		// sway so much that the next step had to follow, and so on.
		const float tall = GetTall(), length = m_Body.LegLength, second = std::sqrt(length * tall / Gravity), swing = 0.9f * second * std::sqrt(tall);
		const int other = 1 - it.Foot;
		it.Time += seconds;
		// Whoever tips over like a pole stops when a foot lands this far ahead. That depends on how fast they really go,
		// because falling makes them faster, whatever they want.
		const float side = it.Foot == 0 ? -1.0f : 1.0f, room = 0.06f * length;
		glm::vec2 lands = m_Goes * second * 1.1f;
		lands.x = side * std::max(lands.x * side, -room);
		if (glm::length(lands) > 0.55f * length)
			lands *= 0.55f * length / glm::length(lands);
		const float way = std::min(it.Time / swing, 1.0f);
		it.Aside[it.Foot] = glm::mix(it.From, lands, glm::smoothstep(0.0f, 1.0f, way));
		it.Aside[other] -= m_Goes * seconds; // It stays on its spot while the body goes on.
		it.Aside[other].x = -side * std::max(it.Aside[other].x * -side, -room);
		const float lift = 0.12f * tall * tall * length * std::sin(way * glm::pi<float>());

		float farthest = 0.0f;
		for (const glm::vec2& aside : it.Aside)
			farthest = std::max(farthest, glm::length(aside));
		const float drop = (length - std::sqrt(std::max(length * length - farthest * farthest, 0.25f * length * length))) * it.Share * glm::clamp(tall * 4.0f - 3.0f, 0.0f, 1.0f); // Bent legs reach far enough.
		pose.HipsHeight -= drop;
		for (int k = 0; k < 2; ++k)
		{
			const uint32_t upper = k == 0 ? PersonBody::UpperLegL : PersonBody::UpperLegR;
			const glm::vec3 now = m_Body.GetFoot(pose, upper);
			m_Body.PutFoot(pose, upper, now + glm::vec3(it.Aside[k].x, k == it.Foot ? lift : 0.0f, it.Aside[k].y) * it.Share + glm::vec3(0.0f, drop, 0.0f));
		}

		// Steps make them sway a little, so waiting until they are quite calm would mean to go on for ever. When a foot is
		// down and the other one isn't far off, standing on both is enough to stop the rest.
		const float goes = glm::length(m_Goes) * second / length;
		if (m_Yields > 0.0f || m_Tips)
			it.Ends = false;
		else if ((way >= 1.0f && goes < 0.13f && glm::length(it.Aside[other]) < 0.13f * length) || (goes < 0.1f && farthest < 0.09f * length))
			it.Ends = true;
		if (way >= 1.0f)
		{
			it.Foot = other;
			it.From = it.Aside[other];
			it.Time = 0.0f;
		}
		if (it.Ends || (glm::length(m_Asked) > 0.8f && m_Yields <= 0.0f)) // Or they want to walk again.
			it.Share = std::max(it.Share - seconds * 6.0f, 0.0f);
		else
			it.Share = std::min(it.Share + seconds * 6.0f, 1.0f);
	}

	void PersonMuscles::PutWeight(PersonPose& pose, float seconds)
	{
		std::array<glm::quat, PartCount> turns;
		std::array<glm::vec3, PartCount> places;
		std::array<glm::vec3, 2> feet;
		glm::vec3 off(0.0f);
		for (uint32_t i = 0; i < PartCount; ++i)
		{
			const PersonBody::Part& part = m_Body.Parts[i];
			turns[i] = i == 0 ? pose.Turns[0] : turns[part.Parent] * pose.Turns[i];
			places[i] = i == 0 ? glm::vec3(0.0f) : places[part.Parent] + turns[part.Parent] * part.Offset;
			const glm::vec3 middle = places[i] + turns[i] * part.Middle;
			off += middle * (part.Mass / m_Body.Mass);
			for (int k = 0; k < 2; ++k)
				if (i == Feet[k])
					feet[k] = middle;
		}
		// While they walk, only the average over some steps counts, and the weight is a little ahead, the more the faster.
		// Whoever stands on one leg, such as for a kick, has it above that foot.
		const float length = m_Body.LegLength, walks = std::min(glm::length(m_Asked) * 2.0f, 1.0f), higher = (feet[1].y - feet[0].y) / length;
		const float onLeft = 0.5f + 0.5f * (1.0f - walks) * glm::smoothstep(0.08f, 0.2f, std::abs(higher)) * (higher > 0.0f ? 1.0f : -1.0f);
		off -= glm::mix(feet[1], feet[0], onLeft);
		const float share = m_HasMotion ? 1.0f - std::exp(-seconds / glm::mix(0.12f, 0.5f, walks)) : 1.0f;
		m_Weight += (glm::vec2(off.x, off.z) - m_Weight) * share;
		const glm::vec2 wrong = m_Weight - m_Asked * (0.15f * std::sqrt(length / Gravity) * (1.0f - m_Rescue.Share));
		const float much = glm::length(wrong), fine = 0.025f * length;
		if (much <= fine)
			return;
		const glm::vec2 aside = wrong * (std::min(much - fine, 0.2f * length) / much);
		for (const uint32_t upper : { PersonBody::UpperLegL, PersonBody::UpperLegR })
			m_Body.PutFoot(pose, upper, m_Body.GetFoot(pose, upper) + glm::vec3(aside.x, 0.0f, aside.y));
	}

	float PersonMuscles::GetTall() const
	{
		return glm::clamp(m_Wanted.HipsHeight / std::max(m_Body.HipsHeight, 1e-3f), 0.3f, 1.0f);
	}

	void PersonMuscles::Ease(PersonPose& pose, float seconds)
	{
		// Nobody goes down faster than they fall. When a motion asks for it, all parts take a little longer together, so
		// that the feet still fit to the hips and to the weight above them.
		if (m_HasMotion && seconds > 1e-5f)
		{
			const float fast = std::sqrt(Gravity * m_Body.LegLength), cosine = std::abs(glm::dot(pose.Turns[Hips], m_Motion.Turns[Hips]));
			const float way = std::max(std::abs(pose.HipsHeight - m_Motion.HipsHeight) / (0.3f * fast), 2.0f * std::acos(std::min(cosine, 1.0f)) / 2.5f) / seconds;
			if (way > 1.0f)
			{
				for (uint32_t i = 0; i < PartCount; ++i)
					pose.Turns[i] = glm::slerp(m_Motion.Turns[i], pose.Turns[i], 1.0f / way);
				pose.HipsHeight = glm::mix(m_Motion.HipsHeight, pose.HipsHeight, 1.0f / way);
			}
		}
		m_Motion = pose;
	}

	void PersonMuscles::Want(const PersonPose& motion, float seconds, bool walks)
	{
		PersonPose pose = motion;
		if (walks)
		{
			Ease(pose, seconds);
			PutWeight(pose, seconds);
			m_HasMotion = true;
		}
		if (walks && m_Rescue.Share > 0.0f)
			TakeRescueSteps(pose, seconds);
		else if (walks)
			TurnSteps(pose);
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			Joint& joint = m_Joints[i];
			const glm::vec3 wanted = ToNumbers(i, pose.Turns[i]);
			joint.WantedSpeed = m_HasPose && seconds > 1e-5f ? glm::clamp((wanted - joint.Wanted) / seconds, -20.0f, 20.0f) : glm::vec3(0.0f);
			joint.Wanted = wanted;
		}
		m_Wanted = pose;
		m_HasPose = true;
	}

	void PersonMuscles::See(const PhysicsSystem& physics, const glm::vec3& move, float turn, float* inputs)
	{
		const float length = m_Body.LegLength, second = std::sqrt(length / Gravity), fast = length / second;
		const glm::vec3 up = NormalOr(-physics.GetGravity(), { 0.0f, 1.0f, 0.0f });
		const PersonBody& body = m_Body;
		std::array<BodyPose, PartCount> poses;
		std::array<glm::vec3, PartCount> spins;
		glm::vec3 middle(0.0f), speed(0.0f);
		for (uint32_t i = 0; i < PartCount; ++i)
		{
			poses[i] = physics.GetPose(m_Objects[i]);
			spins[i] = physics.GetAngularVelocity(m_Objects[i]);
			const float share = body.Parts[i].Mass / body.Mass;
			middle += (poses[i].Position + poses[i].Rotation * body.Parts[i].Middle) * share;
			speed += physics.GetLinearVelocity(m_Objects[i]) * share;
		}
		const BodyPose& hips = poses[Hips];
		m_Speed = speed;

		// Which way it should look. Whoever gets turned round by a hit doesn't have to turn all the way back.
		m_Turning += glm::clamp(turn - m_Turning, -8.0f * TurnSeconds, 8.0f * TurnSeconds);
		m_Base = glm::normalize(glm::angleAxis(m_Turning * TurnSeconds, up) * m_Base);
		const glm::quat turned = hips.Rotation * glm::conjugate(body.Parts[Hips].Turn);
		const glm::vec3 looks = LevelWay(turned, up), should = m_Base * glm::vec3(0.0f, 0.0f, -1.0f);
		const float off = std::atan2(glm::dot(glm::cross(should, looks), up), glm::dot(should, looks));
		constexpr float most = 0.9f;
		m_Base = BaseFor(NormalOr(glm::angleAxis(off - glm::clamp(off, -most, most), up) * should, should), up);
		const glm::quat back = glm::conjugate(m_Base);

		// Whoever gets shoved goes along with it, and slows down with a few steps. Holding on to the spot would only
		// make them fall. Only the jolt itself counts. When this followed the speed of the body instead, the brain soon
		// found out that it could stroll away after every shove.
		m_Yields = std::max(m_Yields - TurnSeconds, 0.0f);
		const glm::vec3 jolt = back * (speed - m_SpeedBefore);
		const float much = glm::length(glm::vec2(jolt.x, jolt.z));
		m_SpeedBefore = speed;
		if (much > Jolt)
		{
			const bool stood = glm::length(m_Asked) < 0.5f;
			m_IsMirrored = jolt.x > 0.0f;
			m_Asked += glm::vec2(jolt.x, jolt.z);
			m_Yields = std::min(std::max(m_Yields, much / Braking + 0.3f), 2.0f);
			if (m_Rescue.Share > 0.0f)
			{
				m_Rescue.Share = 1.0f; // It is stepping already.
				m_Rescue.Ends = false;
			}
			else if (stood)
				BeginRescue(m_Asked);
		}
		// Nobody gets to full speed at once.
		const glm::vec3 wish = back * move;
		const glm::vec2 more = glm::vec2(wish.x, wish.z) - m_Asked;
		const float quickest = (m_Yields > 0.0f ? Braking : 5.0f) * TurnSeconds;
		m_Asked += glm::length(more) > quickest ? more * (quickest / glm::length(more)) : more;

		// The ground below the feet
		float levels = 0.0f;
		glm::vec3 carried(0.0f);
		int standing = 0;
		std::array<glm::vec3, 2> places;
		m_Judgement.Slip = 0.0f;
		for (int k = 0; k < 2; ++k)
		{
			Foot& foot = m_Feet[k];
			const BodyPose& pose = poses[Feet[k]];
			const PersonBody::Part& part = body.Parts[Feet[k]];
			const glm::vec3 centre = pose.Position + pose.Rotation * part.Middle;
			const glm::vec3 half = part.Collider.HalfExtents * (glm::length(part.Middle) / std::max(glm::length(part.Collider.Offset), 1e-6f));
			const glm::mat3 axes = glm::mat3_cast(pose.Rotation * part.Collider.Rotation);
			const float lowest = glm::dot(centre, up) - std::abs(glm::dot(axes[0], up)) * half.x - std::abs(glm::dot(axes[1], up)) * half.y - std::abs(glm::dot(axes[2], up)) * half.z;
			const RaycastHit hit = physics.Raycast(centre + up * 0.35f * length, centre - up * 0.8f * length, m_Settings.GroundMask, m_Own);
			const float high = hit ? glm::dot(hit.Point, up) : (m_IsFresh ? glm::dot(hips.Position, up) - body.HipsHeight : m_Level) - (m_IsFresh ? 0.0f : 0.2f * length);
			const bool touches = hit && lowest < high + 0.02f * length;
			if (touches && foot.Touches && !m_IsFresh)
			{
				const glm::vec3 slid = (centre - foot.Place) / TurnSeconds;
				m_Judgement.Slip += 0.5f * glm::length(slid - up * glm::dot(slid, up)) / fast;
			}
			if (touches || (m_IsFresh && hit)) // At first both feet may be a hair above a train that moves.
			{
				carried += physics.GetLinearVelocity(hit.Entity);
				++standing;
			}
			foot.Touches = touches;
			foot.Level = high;
			foot.Place = centre;
			const glm::vec3 aside = back * (centre - hips.Position);
			foot.Aside = { aside.x, aside.z };
			places[k] = back * (pose.Position - hips.Position) / length;
			levels += high * 0.5f;
		}
		if (standing > 0)
			m_GroundSpeed += (carried / static_cast<float>(standing) - m_GroundSpeed) * (m_IsFresh ? 1.0f : 0.3f);
		if (m_IsFresh) // Whoever stands on a train doesn't want to run as fast as the train.
		{
			const glm::vec3 rides = back * m_GroundSpeed;
			m_Asked -= glm::vec2(rides.x, rides.z);
		}
		m_Level = m_IsFresh ? levels : m_Level + (levels - m_Level) * 0.3f;
		const float height = glm::dot(hips.Position, up) - m_Level;
		m_Place = hips.Position - up * height;

		// How the motion wants it
		std::array<glm::quat, PartCount> wantedTurns;
		std::array<glm::vec3, PartCount> wantedPlaces;
		wantedTurns[Hips] = m_Wanted.Turns[Hips];
		wantedPlaces[Hips] = glm::vec3(0.0f);
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			const uint32_t above = body.Parts[i].Parent;
			wantedTurns[i] = wantedTurns[above] * m_Wanted.Turns[i];
			wantedPlaces[i] = wantedPlaces[above] + wantedTurns[above] * body.Parts[i].Offset;
		}

		const bool shouldStand = glm::length(m_Asked) < 0.3f && glm::length(wish) < 0.3f && !m_IsFresh;
		// Somebody tips over once the spot where they would come to rest isn't above their feet any more. A step can
		// still catch them then. Waiting until they are fast would be too late.
		const glm::vec3 rest = back * (middle - hips.Position + (speed - m_GroundSpeed) * second * std::sqrt(GetTall()));
		const glm::vec2 rests = glm::vec2(rest.x, rest.z) - 0.5f * (m_Feet[0].Aside + m_Feet[1].Aside), apart = m_Feet[1].Aside - m_Feet[0].Aside;
		const float wide = glm::length(apart);
		const glm::vec2 along = wide > 0.05f * length ? apart / wide : glm::vec2(1.0f, 0.0f);
		const float to = glm::dot(rests, along) / (0.5f * wide + 0.06f * length), across = (rests.x * along.y - rests.y * along.x) / (0.16f * length);
		m_Tips = to * to + across * across > 1.0f;
		if (shouldStand && m_Tips && m_Rescue.Share <= 0.0f)
		{
			m_IsMirrored = rests.x > 0.0f;
			BeginRescue(rests);
		}
		// To crouch or to stop walking, the feet often have to go somewhere else. Without a step they would stick to the
		// ground, and nobody can hold the balance in a pose that their feet don't have.
		if (shouldStand && m_Rescue.Share <= 0.0f && m_Yields <= 0.0f && m_Feet[0].Touches && m_Feet[1].Touches)
		{
			std::array<glm::vec2, 2> aside;
			for (int k = 0; k < 2; ++k)
			{
				const glm::vec3 wrong = places[k] * length - wantedPlaces[Feet[k]];
				aside[k] = { wrong.x, wrong.z };
			}
			if (glm::length(aside[1] - aside[0]) > 0.23f * length) // More than the last step may leave, or they would never stop.
				BeginStep(aside);
		}

		size_t at = 0;
		const auto tell = [&](float value) { inputs[at++] = std::isfinite(value) ? glm::clamp(value, -20.0f, 20.0f) : 0.0f; };
		const auto tellAll = [&](const glm::vec3& value) { tell(value.x); tell(value.y); tell(value.z); };
		const glm::quat isTurned = back * turned, wantsTurned = m_Wanted.Turns[Hips] * glm::conjugate(body.Parts[Hips].Turn);
		tellAll(isTurned * glm::vec3(0.0f, 1.0f, 0.0f));
		tellAll(isTurned * glm::vec3(0.0f, 0.0f, 1.0f));
		tellAll(wantsTurned * glm::vec3(0.0f, 1.0f, 0.0f));
		tellAll(wantsTurned * glm::vec3(0.0f, 0.0f, 1.0f));
		tell(height / length);
		tell(m_Wanted.HipsHeight / length);
		const glm::vec3 goes = back * (speed - m_GroundSpeed) / fast;
		m_Goes = glm::vec2(goes.x, goes.z) * fast;
		tellAll(goes);
		tellAll(back * spins[Hips] * second);
		tell(m_Asked.x / fast); tell(m_Asked.y / fast); tell(m_Turning * second);
		tellAll(back * (middle - hips.Position) / length);

		std::array<glm::vec3, PartCount> now, speeds;
		float poseOff = 0.0f, motionOff = 0.0f, weights = 0.0f;
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			const PersonBody::Part& part = body.Parts[i];
			const glm::quat turnNow = glm::conjugate(poses[part.Parent].Rotation) * poses[i].Rotation;
			const glm::vec3 spin = glm::conjugate(poses[i].Rotation) * (spins[i] - spins[part.Parent]); // As the part sees it
			now[i] = ToNumbers(i, turnNow);
			speeds[i] = part.IsHinge ? glm::vec3(glm::dot(spin, part.Axis), 0.0f, 0.0f) : part.Zero * spin;
			// Legs count more than arms, because they carry everything.
			const float weight = i >= PersonBody::UpperLegL ? 1.0f : i >= PersonBody::UpperArmL ? 0.75f : 1.0f;
			const glm::vec3 wrong = part.IsHinge ? now[i] - m_Joints[i].Wanted : ToVector(glm::conjugate(m_Wanted.Turns[i]) * turnNow), late = speeds[i] - m_Joints[i].WantedSpeed;
			poseOff += weight * glm::dot(wrong, wrong);
			motionOff += weight * glm::dot(late, late);
			weights += weight;
		}
		const auto tellJoints = [&](const auto& valueOf)
		{
			for (uint32_t i = 1; i < PartCount; ++i)
			{
				const glm::vec3 value = valueOf(i);
				tell(value.x);
				if (!body.Parts[i].IsHinge) { tell(value.y); tell(value.z); }
			}
		};
		tellJoints([&](uint32_t i) { return now[i]; });
		tellJoints([&](uint32_t i) { return speeds[i] * second; });
		tellJoints([&](uint32_t i) { return m_Joints[i].Wanted; });
		tellJoints([&](uint32_t i) { return m_Joints[i].WantedSpeed * second; });
		tellJoints([&](uint32_t i) { return m_Joints[i].Adds; });

		m_Judgement.FeetOff = 0.0f;
		for (int k = 0; k < 2; ++k)
		{
			const glm::vec3 wanted = wantedPlaces[Feet[k]] / length;
			tellAll(places[k]);
			tell(m_Feet[k].Touches ? 1.0f : 0.0f);
			tell((m_Feet[k].Level - m_Level) / length);
			tellAll(wanted);
			tell((m_Wanted.HipsHeight - body.SoleHeight) / length + wanted.y);
			const glm::vec3 wrong = places[k] - wanted;
			m_Judgement.FeetOff += 0.5f * glm::dot(wrong, wrong);
		}

		m_Judgement.PoseOff = poseOff / weights;
		m_Judgement.MotionOff = motionOff / weights;
		m_Judgement.HipsOff = glm::length(ToVector(glm::conjugate(wantsTurned) * isTurned));
		m_Judgement.HeightOff = (height - m_Wanted.HipsHeight) / length;
		m_Judgement.SpeedOff = glm::length(glm::vec2(goes.x, goes.z) - m_Asked / fast);
		m_Judgement.TurnOff = std::abs(glm::clamp(off, -most, most));
		m_Judgement.IsDown = height < 0.55f * std::min(body.HipsHeight, m_Wanted.HipsHeight) || glm::dot(isTurned * glm::vec3(0.0f, 1.0f, 0.0f), wantsTurned * glm::vec3(0.0f, 1.0f, 0.0f)) < 0.35f;
		m_Freedom = m_Yields > 0.0f || m_Judgement.HipsOff > 0.45f ? 1.0f : std::max(m_Freedom - 1.5f * TurnSeconds, 0.0f);
		m_IsFresh = false;

		if (m_IsMirrored)
		{
			std::array<float, InputCount> seen;
			std::copy_n(inputs, seen.size(), seen.begin());
			Mirror(seen.data(), inputs, TheMirror().InputFrom, TheMirror().InputSign);
		}
	}

	void PersonMuscles::Decide(const float* outputs)
	{
		std::array<float, OutputCount> own;
		if (m_IsMirrored)
		{
			Mirror(outputs, own.data(), TheMirror().OutputFrom, TheMirror().OutputSign);
			outputs = own.data();
		}
		const auto most = [](float value) { return std::isfinite(value) ? glm::clamp(value, -2.0f, 2.0f) : 0.0f; };
		float effort = 0.0f, haste = 0.0f;
		size_t at = 0;
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			glm::vec3 adds(most(outputs[at++]), 0.0f, 0.0f);
			if (!m_Body.Parts[i].IsHinge)
			{
				adds.y = most(outputs[at++]);
				adds.z = most(outputs[at++]);
			}
			const glm::vec3 change = adds - m_Joints[i].Adds;
			effort += glm::dot(adds, adds);
			haste += glm::dot(change, change);
			m_Joints[i].Adds = adds;
		}
		m_Judgement.Effort = effort / JointNumbers;
		m_Judgement.Haste = haste / JointNumbers;
	}

	float PersonMuscles::GetReach(uint32_t part) const
	{
		if (part >= PersonBody::UpperLegL)
			return Reach;
		return Reach * glm::mix(part >= PersonBody::UpperArmL ? 0.25f : 0.4f, 1.0f, m_Freedom);
	}

	void PersonMuscles::Pull(Scene& scene, float later)
	{
		auto& joints = scene.GetRegistry().storage<JointComponent>();
		for (uint32_t i = 1; i < PartCount; ++i)
		{
			if (!joints.contains(m_Objects[i]))
				continue;
			JointComponent& joint = joints.get(m_Objects[i]);
			const PersonBody::Part& part = m_Body.Parts[i];
			const Joint& it = m_Joints[i];
			const glm::vec3 soon = it.WantedSpeed * (Ahead + later);
			const float reach = GetReach(i);
			if (part.IsHinge)
				joint.Target = glm::clamp(it.Wanted.x + soon.x + it.Adds.x * reach, part.Lower, part.Upper);
			else
			{
				const glm::quat zero = glm::conjugate(part.Zero);
				joint.TargetRotation = glm::normalize(ToTurn(zero * (it.Wanted + soon)) * ToTurn(zero * it.Adds * reach));
			}
		}
	}

} // namespace Pillar
