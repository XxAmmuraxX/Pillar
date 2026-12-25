#include "Muscles.h"
#include "WeightShift.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Creatures/CreatureComponent.h"
#include "Pillar/ECS/Components/Physics/JointComponent.h"
#include "Pillar/ECS/Scene.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Pillar {

	namespace {

		constexpr float Gravity = 9.81f;
		constexpr float Reach = 0.25f;  // How far the brain can move a foot away from the example. 1 is the length of the leg. Less for whoever creeps.
		constexpr float LegWeight = 0.3f; // Of all legs together. 1 is the weight of the body.
		constexpr float Ahead = 0.05f;  // Motors arrive late, so they get to know a little earlier where to go. In seconds

	}

	std::string Muscles::GetPurpose(const WalkPlan& plan)
	{
		return "walk 1, " + std::string(plan.Kind == WalkKind::Solid ? "3D, " : "from the side, ") + std::to_string(plan.Legs.size()) + " legs";
	}

	// This has to fit what See writes and what Decide reads.
	BrainMirror Muscles::GetMirror(const WalkPlan& plan)
	{
		if (plan.Kind != WalkKind::Solid)
			return {};
		std::vector<uint32_t> twin(plan.Legs.size());
		for (size_t i = 0; i < plan.Legs.size(); ++i)
		{
			const WalkPlan::Leg& leg = plan.Legs[i];
			const auto isTwin = [&](const WalkPlan::Leg& other)
			{
				const glm::vec3 turned(-1.0f, 1.0f, 1.0f);
				return other.Solver.GetPartCount() == leg.Solver.GetPartCount() && glm::distance(other.Home, leg.Home * turned) < 0.03f * leg.Length
					&& glm::distance(other.Hip, leg.Hip * turned) < 0.03f * leg.Length && std::abs(other.Length - leg.Length) < 0.03f * leg.Length;
			};
			const auto found = std::find_if(plan.Legs.begin(), plan.Legs.end(), isTwin);
			if (found == plan.Legs.end())
				return {};
			twin[i] = static_cast<uint32_t>(found - plan.Legs.begin());
		}

		// Only what points to the right changes its sign, and what turns to the left or right.
		BrainMirror mirror;
		const float body[14] = { -1, 1, 1, -1, 1, 1, 1, -1, -1, 1, -1, 1, -1, 1 };
		const float each[16] = { -1, 1, 1, -1, 1, 1, -1, 1, 1, 1, 1, 1, 1, -1, 1, 1 };
		for (uint32_t i = 0; i < 14; ++i)
		{
			mirror.InputFrom.push_back(i);
			mirror.InputSign.push_back(body[i]);
		}
		mirror.OutputFrom.push_back(0);
		mirror.OutputSign.push_back(1.0f);
		for (const uint32_t other : twin)
		{
			for (uint32_t i = 0; i < 16; ++i)
			{
				mirror.InputFrom.push_back(14 + other * 16 + i);
				mirror.InputSign.push_back(each[i]);
			}
			for (uint32_t i = 0; i < 3; ++i)
			{
				mirror.OutputFrom.push_back(1 + other * 3 + i);
				mirror.OutputSign.push_back(i == 0 ? -1.0f : 1.0f);
			}
		}
		return mirror;
	}

	void Muscles::Start(Scene& scene, PhysicsSystem& physics, entt::entity body, const WalkPlan& plan, const std::vector<LegChain*>& chains, const Settings& settings)
	{
		entt::registry& registry = scene.GetRegistry();
		m_Plan = plan;
		m_Settings = settings;
		m_Body = body;
		m_Own = { body };
		TransformComponent world;
		world.SetFromMatrix(scene.ComputeWorldTransform(body));
		m_Scale = world.Scale;
		m_Mass = std::max(physics.GetMass(body), 0.001f) * (1.0f + LegWeight); // With the legs

		uint32_t parts = 0;
		for (size_t number = 0; number < plan.Legs.size(); ++number)
			parts += chains[number] ? chains[number]->Count : plan.Legs[number].Solver.GetPartCount();
		const float mass = m_Mass / (1.0f + LegWeight), partMass = std::max(mass * LegWeight / std::max(parts, 1u), 0.001f);
		// Half of the legs have to carry everything, also when they reach far out.
		const float usual = m_Mass * Gravity / std::max(plan.Legs.size() * 0.5f, 1.0f);

		// Thick legs are heavier than thin ones, and those that carry more are stronger.
		m_Legs.assign(plan.Legs.size(), Leg());
		float shares = 0.0f, thicknesses = 0.0f, there = 0.0f;
		for (size_t number = 0; number < m_Legs.size(); ++number)
			if (chains[number])
			{
				const LegComponent& own = registry.get<LegComponent>(chains[number]->Tip);
				m_Legs[number].Share = own.Share > 0.0f ? own.Share : 1.0f;
				m_Legs[number].Lift = own.StepHeight > 0.0f && settings.StepHeight > 0.0f ? own.StepHeight / settings.StepHeight : 1.0f;
				m_Legs[number].Thickness = std::max(own.Thickness, 0.01f);
				shares += m_Legs[number].Share;
				thicknesses += m_Legs[number].Thickness;
				++there;
			}
		for (size_t number = 0; number < m_Legs.size(); ++number)
		{
			Leg& leg = m_Legs[number];
			if (!chains[number])
				continue;
			LegChain& chain = *chains[number];
			const float length = plan.Legs[number].Length, size = length / plan.Legs[number].Solver.GetLength();
			if (chain.AddedBodies == 0)
				AddLegBodies(scene, physics, body, chain, plan.Kind, size, partMass * leg.Thickness * there / thicknesses, true);
			const float load = usual * std::max(leg.Share * there / shares, 1.0f);
			leg.Bone = registry.get<TransformComponent>(chain.Tip).Position * size;
			for (uint32_t i = 0; i < chain.Count; ++i)
			{
				m_Own.push_back(chain.Parts[i]);
				auto* joint = registry.try_get<JointComponent>(chain.Parts[i]);
				if (!joint || (chain.AddedBodies & (1u << i)) == 0)
					continue;
				joint->Motor = JointMotor::Holds;
				joint->Strength = load * length * 1.2f * settings.Strength;
				joint->Stiffness = load * length * 8.0f * settings.Strength;
				joint->Brake = joint->Stiffness * Ahead;
				leg.Stiffness = joint->Stiffness;
				if (joint->Type == JointType::Ball)
					joint->SwingLimit = 1.4f;
			}
			leg.IsThere = true;
			leg.Chain = chain;
		}
		Forget();
	}

	void Muscles::Relax(Scene& scene)
	{
		entt::registry& registry = scene.GetRegistry();
		for (Leg& leg : m_Legs)
			for (uint32_t i = 0; leg.IsThere && i < leg.Chain.Count; ++i)
				if (auto* joint = registry.valid(leg.Chain.Parts[i]) ? registry.try_get<JointComponent>(leg.Chain.Parts[i]) : nullptr)
					joint->Motor = JointMotor::Off;
	}

	void Muscles::Forget()
	{
		m_IsFresh = true;
		m_Asked = m_Going = m_Goes = m_ExtraShare = m_Shift = m_ShiftGoal = m_ShiftSpeed = m_ShiftGains = glm::vec2(0.0f);
		m_Turning = m_Hurry = 0.0f;
		m_Judgement = {};
		for (Leg& leg : m_Legs)
			leg.Moves = glm::vec3(0.0f);
	}

	void Muscles::See(const PhysicsSystem& physics, const glm::vec3& move, float turn, float* inputs)
	{
		const float length = m_Plan.GetLegLength(), second = std::sqrt(length / Gravity), fast = length / second;
		const BodyPose pose = physics.GetPose(m_Body);
		const glm::vec3 worldUp = NormalOr(-physics.GetGravity(), { 0.0f, 1.0f, 0.0f });
		const WalkFrame frame(m_Plan.Kind, pose, worldUp);
		const glm::vec3 speed = frame.ToPlan(physics.GetLinearVelocity(m_Body)), spin = frame.ToPlan(physics.GetAngularVelocity(m_Body));
		const glm::vec3 up = frame.ToPlan(pose.Rotation * glm::vec3(0.0f, 1.0f, 0.0f));
		const glm::vec2 lean(up);

		// Nobody gets to full speed at once.
		glm::vec2 wanted = frame.ToPlan(move);
		if (glm::length(wanted) > m_Plan.GetTopSpeed())
			wanted *= m_Plan.GetTopSpeed() / glm::length(wanted);
		const glm::vec2 more = wanted - m_Asked;
		const float most = m_Plan.GetTopSpeed() * TurnSeconds / 0.6f;
		m_Asked += glm::length(more) > most ? more * (most / glm::length(more)) : more;
		if (m_Plan.Kind == WalkKind::Side)
			m_Asked.y = turn = 0.0f;
		m_Turning += glm::clamp(turn - m_Turning, -4.0f * TurnSeconds, 4.0f * TurnSeconds);

		// Something always slows it down, such as soft joints. So it tries for a little more than it was asked,
		// until the speed fits. That share stays when it turns. Whoever has lost a leg may be slow.
		m_Going = m_Asked;
		if (m_KeepsUp && std::all_of(m_Legs.begin(), m_Legs.end(), [](const Leg& leg) { return leg.IsThere; }))
		{
			const glm::vec2 off = m_Asked - glm::vec2(speed);
			const float least = 0.15f * m_Plan.GetTopSpeed(), size = std::max(glm::dot(m_Asked, m_Asked), least * least);
			m_ExtraShare += glm::vec2(glm::dot(m_Asked, off), m_Asked.x * off.y - m_Asked.y * off.x) * (0.6f * TurnSeconds / size);
			if (glm::length(m_ExtraShare) > 0.3f)
				m_ExtraShare *= 0.3f / glm::length(m_ExtraShare);
			m_Going += m_Asked * m_ExtraShare.x + glm::vec2(-m_Asked.y, m_Asked.x) * m_ExtraShare.y;
		}
		const float pace = glm::length(m_Going) + std::abs(m_Turning) * m_Plan.GetRadius();
		m_Clock += TurnSeconds / m_Plan.GetCycleTime(pace) * (1.0f + 0.4f * m_Hurry);
		m_Clock -= std::floor(m_Clock);
		const float lift = m_Settings.StepHeight * length * glm::smoothstep(0.02f, 0.12f, pace / m_Plan.GetTopSpeed());
		ShiftWeight(pace, lift > 0.0f);
		m_Goes = m_Going + m_ShiftSpeed;

		// Where the ground is below each foot, and where the feet are
		const float stand = m_Plan.GetStandHeight();
		const auto levelAt = [&](const glm::vec3& place, float otherwise)
		{
			const glm::vec3 spot = frame.ToWorld({ place.x, place.y, 0.0f });
			const RaycastHit hit = physics.Raycast(spot + worldUp * 0.2f * length, spot - worldUp * (stand + 0.8f * length), m_Settings.GroundMask, m_Own);
			return hit ? glm::dot(hit.Point, worldUp) : otherwise;
		};
		const float height = glm::dot(pose.Position, worldUp);
		if (m_IsFresh)
			m_Level = height - stand;
		float levels = 0.0f, count = 0.0f;
		for (size_t i = 0; i < m_Legs.size(); ++i)
		{
			Leg& leg = m_Legs[i];
			leg.Example = m_Plan.GetPerfectFoot(i, m_Clock, m_Going, m_Turning, lift * leg.Lift);
			leg.Example.Place -= glm::vec3(m_Shift, 0.0f);
			if (!leg.IsThere)
				continue;
			leg.Level = levelAt(leg.Example.Place, m_Level - 0.3f * length);
			if (!leg.Example.IsPlanted && lift > 0.0f) // The step that it is about to take may go up.
			{
				const glm::vec3& home = m_Plan.Legs[i].Home;
				const glm::vec2 speedThere = m_Going + glm::vec2(-home.y, home.x) * (m_Plan.Kind == WalkKind::Solid ? -m_Turning : m_Turning);
				leg.Level = std::max(leg.Level, levelAt(home + glm::vec3(speedThere * m_Plan.GetStanceTime(i, pace) * 0.5f, 0.0f), leg.Level));
			}
			levels += leg.Level;
			count += 1.0f;
		}
		m_Level = count > 0.0f ? levels / count : height - stand;

		size_t at = 0;
		const auto tell = [&](float value) { inputs[at++] = value; };
		tell(lean.x); tell(lean.y); tell(up.z);
		tell(speed.x / fast); tell(speed.y / fast); tell(speed.z / fast);
		tell(spin.x * second); tell(spin.y * second); tell(spin.z * second);
		const float heightOff = (height - m_Level - stand) / length;
		tell(heightOff);
		tell(m_Goes.x / fast); tell(m_Goes.y / fast); tell(m_Turning * second);
		tell(m_Hurry);

		m_Judgement.FeetOff = m_Judgement.Slip = 0.0f;
		for (size_t i = 0; i < m_Legs.size(); ++i)
		{
			Leg& leg = m_Legs[i];
			if (!leg.IsThere)
			{
				for (int k = 0; k < 16; ++k)
					tell(0.0f);
				continue;
			}
			const BodyPose shin = physics.GetPose(leg.Chain.Parts[leg.Chain.Count - 1]);
			const glm::vec3 foot = shin.Position + shin.Rotation * leg.Bone;
			const glm::vec3 place = frame.ToPlan(foot - pose.Position);
			const glm::vec3 moved = m_IsFresh ? glm::vec3(0.0f) : (place - leg.Place) / TurnSeconds;
			const glm::vec3 slid = m_IsFresh ? glm::vec3(0.0f) : (foot - leg.Foot) / TurnSeconds;
			const RaycastHit below = physics.Raycast(foot + worldUp * 0.12f * length, foot - worldUp * leg.Thickness * 1.8f, m_Settings.GroundMask, m_Own);
			if (below && leg.Touches)
				m_Judgement.Slip += glm::length(frame.Level(slid)) / (fast * count);
			leg.Touches = static_cast<bool>(below);
			leg.Ground = below.Entity;
			leg.Normal = below ? below.Normal : worldUp;
			leg.Foot = foot;
			leg.Place = place;

			// The example stands level, at its full height above the ground.
			const glm::vec3& home = m_Plan.Legs[i].Home;
			const WalkPlan::FootPlace& perfect = leg.Example;
			const glm::vec3 from = home + glm::vec3(0.0f, 0.0f, m_Level + stand - height);
			const glm::vec3 now = (place - from) / length, should = (perfect.Place - home) / length + glm::vec3(0.0f, 0.0f, (leg.Level - m_Level) / length);
			for (int k = 0; k < 3; ++k) tell(now[k]);
			for (int k = 0; k < 3; ++k) tell(should[k]);
			for (int k = 0; k < 3; ++k) tell(moved[k] / fast);
			tell(leg.Touches ? 1.0f : 0.0f);
			tell(perfect.IsPlanted || lift <= 0.0f ? 1.0f : 0.0f);
			tell((leg.Level - m_Level) / length);
			tell(1.0f);
			for (int k = 0; k < 3; ++k) tell(leg.Moves[k]);
			m_Judgement.FeetOff += glm::dot(now - should, now - should) / count;
		}
		m_Judgement.SpeedOff = glm::length(glm::vec2(speed) - m_Goes) / fast;
		m_Judgement.TopSpeed = m_Plan.GetTopSpeed() / fast;
		m_Judgement.TurnOff = m_Plan.Kind == WalkKind::Side ? 0.0f : std::abs(spin.z - m_Turning) * second;
		m_Judgement.Tilt = glm::length(lean);
		m_Judgement.HeightOff = heightOff;
		m_Judgement.Wobble = m_Plan.Kind == WalkKind::Side ? std::abs(spin.y) * second : glm::length(glm::vec2(spin)) * second + std::abs(speed.z) / fast;
		m_Judgement.IsDown = up.z < 0.45f || height - m_Level < 0.35f * stand;
		m_IsFresh = false;
		m_Turn = pose.Rotation;
		m_Upright = glm::normalize(glm::conjugate(m_Turn) * glm::quat_cast(glm::mat3(frame.A, frame.Up, frame.B)));
		ShareTheLoad(frame, speed, spin, up, height, lift);
	}

	// Where the body would be if it glided is known, and so is when each foot steps. So it is also known how it has to lean, and
	// how its weight has to move from foot to foot. Its feet are then seen from there.
	void Muscles::ShiftWeight(float pace, bool isGoing)
	{
		if (m_Settings.Heft <= 0.0f)
			return;
		std::array<WeightShift::Foot, WeightShift::Most> feet;
		std::array<uint32_t, WeightShift::Most> whose{};
		size_t count = 0;
		const float cycle = m_Plan.GetCycleTime(pace);
		for (size_t i = 0; i < m_Legs.size() && count < feet.size(); ++i)
		{
			m_Legs[i].Load = 0.0f;
			if (!m_Legs[i].IsThere)
				continue;
			WeightShift::Foot foot;
			const glm::vec2 home(m_Plan.Legs[i].Home);
			foot.Share = m_Legs[i].Share;
			foot.Place = foot.Next = home;
			if (isGoing)
			{
				const float beat = m_Clock + m_Plan.GetRhythm(i, pace), time = (beat - std::floor(beat)) * cycle, stance = m_Plan.GetStanceTime(i, pace);
				foot.Air = m_Plan.GetStepTime(i, pace);
				foot.Next = home + m_Going * (0.5f * stance);
				foot.Lands = std::max(foot.Air - time, 0.0f);
				foot.Stood = std::max(time - foot.Air, 0.0f);
				foot.Lifts = foot.Lands > 0.0f ? foot.Lands + stance : cycle - time;
				foot.Place = foot.Next + m_Going * (foot.Air - time);
			}
			whose[count] = static_cast<uint32_t>(i);
			feet[count++] = foot;
		}
		WeightShift::Walk walk;
		walk.Velocity = m_Going;
		walk.Cycle = cycle;
		walk.IsGoing = isGoing;
		walk.Height = m_Plan.GetStandHeight();
		walk.Gravity = Gravity;
		walk.Size = m_Plan.GetLegLength();
		walk.Amount = std::min(m_Settings.Heft, 5.0f);
		const WeightShift::Result result = WeightShift::WorkOut(feet.data(), count, walk);
		glm::vec2 rests(0.0f);
		for (size_t i = 0; i < count; ++i)
		{
			m_Legs[whose[i]].Load = feet[i].Load;
			rests += feet[i].Place * feet[i].Load;
		}
		m_ShiftGoal += (result.Goal - m_ShiftGoal) * (1.0f - std::exp(-TurnSeconds * result.PerSecond / 0.12f));
		m_Shift += (m_ShiftGoal - m_Shift) * (1.0f - std::exp(-TurnSeconds * result.PerSecond));
		m_ShiftSpeed = (m_ShiftGoal - m_Shift) * result.PerSecond;
		m_ShiftGains = (m_Shift - rests) * (result.PerSecond * result.PerSecond);
	}

	// Works out how the ground has to push the body so that it stays level, at the right height and speed, and
	// shares that out between the feet that stand. Without this, the legs would have to give way like springs
	// before they carry anything, and that pushes the feet outwards.
	void Muscles::ShareTheLoad(const WalkFrame& frame, const glm::vec3& speed, const glm::vec3& spin, const glm::vec3& up, float height, float lift)
	{
		const float length = m_Plan.GetLegLength(), stand = m_Plan.GetStandHeight();
		float hips = 0.0f, loads = 0.0f;
		std::array<float, 64> load{};
		for (size_t i = 0; i < m_Legs.size(); ++i)
		{
			hips += glm::length(m_Plan.Legs[i].Hip) / m_Legs.size();
			m_Legs[i].Force = glm::vec3(0.0f);
			if (m_Legs[i].IsThere && i < load.size())
				loads += load[i] = (m_Settings.Heft > 0.0f ? m_Legs[i].Load * m_Legs.size() : lift > 0.0f ? m_Legs[i].Example.Load : 1.0f) * (m_Legs[i].Touches ? 1.0f : 0.1f);
		}
		if (loads < 0.2f)
			return;

		// All of this in plan directions. Giants fall slowly, and have to correct themselves just as slowly, or they tremble.
		const float slower = m_Plan.GetSlowness(), beat = 2.0f * glm::pi<float>() * 1.5f / slower, size = hips * hips + 0.04f * length * length;
		glm::vec3 force = m_Mass * glm::vec3((m_Goes - glm::vec2(speed)) / (0.25f * slower) + m_ShiftGains, Gravity + beat * beat * (m_Level + stand - height) - 1.4f * beat * speed.z);
		const float across = glm::length(glm::vec2(force)), grip = 0.5f * m_Mass * Gravity;
		if (across > grip)
			force = glm::vec3(glm::vec2(force) * (grip / across), force.z);
		force.z = glm::clamp(force.z, 0.0f, 2.0f * m_Mass * Gravity);
		// Turning up towards straight up. Seen as a plan, right, back and up are turned the other way than X, Y and Z.
		const float hand = m_Plan.Kind == WalkKind::Solid ? -1.0f : 1.0f;
		const auto cross = [&](const glm::vec3& a, const glm::vec3& b) { return glm::cross(a, b) * hand; };
		glm::vec3 torque = m_Mass * size * (beat * beat * cross(up, { 0.0f, 0.0f, 1.0f }) - 1.4f * beat * glm::vec3(glm::vec2(spin), 0.0f) + glm::vec3(0.0f, 0.0f, (m_Turning - spin.z) / (0.1f * slower)));
		if (m_Plan.Kind == WalkKind::Side)
		{
			force.y = 0.0f;
			torque = { 0.0f, torque.y, 0.0f };
		}

		// The gentlest forces with that sum: each is a + b x place. That makes six equations for a and b.
		float m[6][7] = {};
		const auto place = [&](size_t i) { return m_Legs[i].Place; };
		for (int column = 0; column < 6; ++column)
		{
			glm::vec3 a(0.0f), b(0.0f), sum(0.0f), turn(0.0f);
			(column < 3 ? a : b)[column % 3] = 1.0f;
			for (size_t i = 0; i < m_Legs.size() && i < load.size(); ++i)
			{
				const glm::vec3 part = (a + cross(b, place(i))) * load[i];
				sum += part;
				turn += cross(place(i), part);
			}
			for (int row = 0; row < 3; ++row)
			{
				m[row][column] = sum[row];
				m[row + 3][column] = turn[row];
			}
			m[column][column] += (column < 3 ? 1e-4f : 0.01f * length * length) * loads;
		}
		for (int row = 0; row < 3; ++row)
		{
			m[row][6] = force[row];
			m[row + 3][6] = torque[row];
		}
		for (int i = 0; i < 6; ++i)
			for (int row = 0; row < 6; ++row)
				if (row != i)
				{
					const float factor = m[row][i] / m[i][i];
					for (int column = i; column < 7; ++column)
						m[row][column] -= factor * m[i][column];
				}
		const glm::vec3 a(m[0][6] / m[0][0], m[1][6] / m[1][1], m[2][6] / m[2][2]), b(m[3][6] / m[3][3], m[4][6] / m[4][4], m[5][6] / m[5][5]);
		for (size_t i = 0; i < m_Legs.size() && i < load.size(); ++i)
		{
			// Feet can only push, and not too much sideways, or they slip.
			glm::vec3 share = (a + cross(b, place(i))) * load[i];
			share.z = glm::clamp(share.z, 0.0f, 1.5f * m_Mass * Gravity);
			const float sideways = glm::length(glm::vec2(share)), most = 0.55f * share.z;
			if (sideways > most)
				share = glm::vec3(glm::vec2(share) * (most / sideways), share.z);
			m_Legs[i].Force = std::isfinite(share.x + share.y + share.z) ? frame.A * share.x + frame.B * share.y + frame.Up * share.z : glm::vec3(0.0f);
		}
	}

	void Muscles::Decide(const float* outputs)
	{
		const auto most = [](float value) { return std::isfinite(value) ? glm::clamp(value, -2.0f, 2.0f) : 0.0f; };
		// The muscles of a giant don't jerk. What its brain asks for arrives little by little.
		const float follows = 1.0f / m_Plan.GetSlowness();
		m_Hurry += (most(outputs[0]) * 0.5f - m_Hurry) * follows;
		float effort = 0.0f, haste = 0.0f, count = 0.0f;
		for (size_t number = 0; number < m_Legs.size(); ++number)
		{
			Leg& leg = m_Legs[number];
			if (!leg.IsThere)
				continue;
			const glm::vec3 asked(most(outputs[1 + number * 3]), m_Plan.Kind == WalkKind::Side ? 0.0f : most(outputs[2 + number * 3]), most(outputs[3 + number * 3]));
			haste += glm::dot(asked - leg.Moves, asked - leg.Moves);
			leg.Moves += (asked - leg.Moves) * follows;
			effort += glm::dot(leg.Moves, leg.Moves);
			count += 1.0f;
		}
		m_Judgement.Effort = effort / std::max(count, 1.0f);
		m_Judgement.Haste = haste / std::max(count, 1.0f);
	}

	void Muscles::Pull(Scene& scene, float later)
	{
		entt::registry& registry = scene.GetRegistry();
		const float length = m_Plan.GetLegLength(), pace = glm::length(m_Going) + std::abs(m_Turning) * m_Plan.GetRadius();
		const float lift = m_Settings.StepHeight * length * glm::smoothstep(0.02f, 0.12f, pace / m_Plan.GetTopSpeed());
		const float clock = m_Clock + (Ahead + later) / m_Plan.GetCycleTime(pace);
		// Whoever creeps takes short steps for its size. A brain that could move its feet far beyond them would only trip it.
		const float reach = Reach * length * std::min(m_Plan.GetQuickness() / 0.4f, 1.0f);
		for (size_t number = 0; number < m_Legs.size(); ++number)
		{
			const Leg& leg = m_Legs[number];
			if (!leg.IsThere)
				continue;
			const WalkPlan::FootPlace perfect = m_Plan.GetPerfectFoot(number, clock, m_Going, m_Turning, lift * leg.Lift);
			const glm::vec3 target = perfect.Place + glm::vec3(-m_Shift - m_ShiftSpeed * (Ahead + later), leg.Level - m_Level) + leg.Moves * reach;
			// A stiff foot lies flat, however the leg above it leans. The leg only takes the ankle to its place.
			const WalkPlan::Leg& plan = m_Plan.Legs[number];
			const glm::vec3 sole = m_Plan.FromPlan(target) / m_Scale;
			const uint32_t ankle = plan.Solver.GetPartCount();
			LegSolver::Pose pose;
			plan.Solver.Solve(sole - m_Upright * plan.Sole, pose);
			glm::quat above(1.0f, 0.0f, 0.0f, 0.0f);
			const LegChain& chain = leg.Chain;
			for (uint32_t i = 0; i < chain.Count; ++i)
			{
				const glm::quat turn = (i < ankle ? pose.Turns[i] : m_Upright) * chain.BuiltTurns[i];
				glm::quat change = glm::normalize(glm::conjugate(chain.StartTurns[i]) * glm::conjugate(above) * turn);
				above = turn;
				auto* joint = registry.try_get<JointComponent>(chain.Parts[i]);
				if (!joint)
					continue;
				// A motor pushes by as much as it is off its target. So the target is moved by what the foot should push.
				const glm::vec3 toFoot = m_Turn * ((sole - pose.Points[std::min(i, ankle)]) * m_Scale);
				glm::vec3 extra = glm::conjugate(m_Turn * turn) * glm::cross(toFoot, leg.Force) * (-1.0f / leg.Stiffness);
				if (joint->Type == JointType::Ball)
				{
					const float angle = glm::length(extra);
					joint->TargetRotation = angle > 1e-5f ? glm::normalize(change * glm::angleAxis(std::min(angle, 1.0f), extra / angle)) : change;
				}
				else
				{
					const float angle = glm::dot(extra, joint->Axis) + std::remainder(2.0f * std::atan2(glm::dot(glm::vec3(change.x, change.y, change.z), joint->Axis), change.w), glm::two_pi<float>());
					joint->Target = joint->HasLimits ? glm::clamp(angle, joint->LowerLimit, joint->UpperLimit) : angle;
				}
			}
		}
	}

} // namespace Pillar
