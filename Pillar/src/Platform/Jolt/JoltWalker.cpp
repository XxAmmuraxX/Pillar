#include "JoltWalker.h"

#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <algorithm>
#include <cmath>

namespace Pillar {

	namespace {

		constexpr float LongAgo = 1000.0f;
		constexpr float OverEdges = 0.15f; // Seconds that it may take to get over the edge of a step
		constexpr float FastestFall = 60.0f; // Metres per second. A person in the air doesn't get any faster.

		float Within(float value, float least, float most) { return std::isfinite(value) ? std::clamp(value, least, most) : least; }

		JPH::Vec3 MoveTowards(JPH::Vec3Arg from, JPH::Vec3Arg to, float most)
		{
			const JPH::Vec3 way = to - from;
			const float length = way.Length();
			return length <= most ? JPH::Vec3(to) : from + way * (most / length);
		}

		struct WalkerFilter final : JPH::BodyFilter
		{
			const JoltWalker::Surroundings& Around;
			JPH::CollisionGroup Own;

			explicit WalkerFilter(const JoltWalker::Surroundings& around) : Around(around), Own(around.FullFilter.GroupFor(around.Rules)) {}

			bool ShouldCollide(const JPH::BodyID& body) const override { return std::find(Around.Ignored.begin(), Around.Ignored.end(), body) == Around.Ignored.end(); }
			bool ShouldCollideLocked(const JPH::Body& body) const override { return !body.IsSensor() && Around.FullFilter.CanCollide(Own, body.GetCollisionGroup()); }
		};

	}

	struct JoltWalker::Filters
	{
		JPH::ObjectLayer Layer;
		JPH::DefaultBroadPhaseLayerFilter Groups;
		JPH::DefaultObjectLayerFilter Layers;
		WalkerFilter Bodies;
		JPH::ShapeFilter Shapes;

		explicit Filters(const Surroundings& around)
			: Layer(JoltLayers::Pack(around.Rules, true)), Groups(around.GroupFilter, Layer), Layers(around.PairFilter, Layer), Bodies(around) {}
	};

	JoltWalker::JoltWalker(JPH::PhysicsSystem& physics, const JPH::Shape& shape, const glm::vec3& position, const glm::quat& rotation)
		: m_Wanted(&shape)
	{
		Make(physics, shape, ToJolt(position), ToJolt(rotation));
	}

	void JoltWalker::Make(JPH::PhysicsSystem& physics, const JPH::Shape& shape, JPH::Vec3Arg position, JPH::QuatArg rotation)
	{
		JPH::CharacterVirtualSettings settings;
		settings.mShape = &shape;
		settings.mEnhancedInternalEdgeRemoval = true; // Otherwise it stumbles over the seams between the triangles of a mesh.
		// It only stands on what is below its foot. The edge of a shelf that touches its chest is no ground.
		const JPH::AABox bounds = shape.GetLocalBounds();
		const JPH::Vec3 half = bounds.GetExtent();
		const float bottom = shape.GetCenterOfMass().GetY() + bounds.mMin.GetY(), foot = std::min({ half.GetX(), half.GetY(), half.GetZ() });
		settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -(bottom + 0.75f * foot));
		m_Character = new JPH::CharacterVirtual(&settings, position, rotation, 0, &physics);
		m_Character->SetListener(&m_Frame);
	}

	JPH::RMat44 JoltWalker::PlaceOfShape(JPH::RVec3Arg position) const
	{
		const JPH::Quat turn = m_Character->GetRotation();
		return JPH::RMat44::sRotationTranslation(turn, position + turn * m_Character->GetShape()->GetCenterOfMass() + m_Up * m_Character->GetCharacterPadding());
	}

	JPH::Vec3 JoltWalker::SlopeAt(JPH::RVec3Arg point, JPH::Vec3Arg normal, const Surroundings& around, const Filters& filters) const
	{
		if (normal.Dot(m_Up) > 0.999f)
			return normal;
		const JPH::RRayCast ray(point - Flat(normal).NormalizedOr(JPH::Vec3::sZero()) * 0.02f + m_Up * 0.1f, m_Up * -0.2f);
		JPH::RayCastResult hit;
		if (!around.Physics.GetNarrowPhaseQueryNoLock().CastRay(ray, hit, filters.Groups, filters.Layers, filters.Bodies))
			return normal;
		const JPH::Body* body = around.Physics.GetBodyLockInterfaceNoLock().TryGetBody(hit.mBodyID);
		const JPH::Vec3 found = body ? body->GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction)) : normal;
		return found.Dot(m_Up) > normal.Dot(m_Up) ? found : normal;
	}

	bool JoltWalker::StepUp(JPH::Vec3Arg forward, float height, float steepest, const Surroundings& around, const Filters& filters)
	{
		// The first thing that is really in the way. What it only slides along doesn't count.
		struct Obstacle final : JPH::CastShapeCollector
		{
			JPH::Vec3 Way;
			JPH::ShapeCastResult Hit;
			float Share = 1.0f;

			explicit Obstacle(JPH::Vec3Arg way) : Way(way.NormalizedOr(JPH::Vec3::sZero())) {}
			bool IsThere() const { return Share < 1.0f; }
			void AddHit(const JPH::ShapeCastResult& hit) override
			{
				if (hit.mFraction >= Share || hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()).Dot(Way) < 0.02f)
					return;
				Hit = hit;
				Share = hit.mFraction;
				UpdateEarlyOutFraction(Share);
			}
		};
		const auto sweep = [&](JPH::RVec3Arg from, JPH::Vec3Arg way, float fatter)
		{
			JPH::ShapeCastSettings settings;
			settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
			settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideOnlyWithActive;
			settings.mExtraConvexRadius = fatter;
			Obstacle obstacle(way);
			const JPH::RShapeCast cast(m_Character->GetShape(), JPH::Vec3::sOne(), PlaceOfShape(from), way);
			around.Physics.GetNarrowPhaseQueryNoLock().CastShape(cast, settings, from, obstacle, filters.Groups, filters.Layers, filters.Bodies, filters.Shapes);
			return obstacle;
		};
		const float gap = m_Character->GetCharacterPadding();
		const JPH::RVec3 start = m_Character->GetPosition();

		const Obstacle above = sweep(start, m_Up * height, 0.0f);
		const float room = height * above.Share - (above.IsThere() ? gap : 0.0f);
		if (room < 0.01f)
			return false;
		const JPH::RVec3 high = start + m_Up * room;

		const float length = forward.Length(), reach = length + gap;
		const float free = std::min(reach * sweep(high, forward * (reach / length), 0.0f).Share - gap, length);
		if (free < 0.05f * length)
			return false; // A wall
		const JPH::RVec3 over = high + forward * (free / length);

		const Obstacle below = sweep(over, m_Up * -room, gap);
		const float drop = room * below.Share;
		if (!below.IsThere() || room - drop < 1e-4f)
			return false; // Nothing there, or not higher than it stands already
		const JPH::RVec3 point = over + below.Hit.mContactPointOn2;
		if (JPH::Vec3(point - m_Footing).Dot(m_Up) > height + 0.005f || SlopeAt(point, -below.Hit.mPenetrationAxis.NormalizedOr(-m_Up), around, filters).Dot(m_Up) < steepest)
			return false; // Too high, or too steep up there
		m_Climbs = below.Hit.mBodyID2;
		m_ClimbPoint = JPH::Vec3(point);
		m_Character->SetPosition(over - m_Up * drop);
		m_Character->RefreshContacts(filters.Groups, filters.Layers, filters.Bodies, filters.Shapes, around.Scratch);
		return true;
	}

	void JoltWalker::Place(const glm::vec3& position)
	{
		m_Character->SetPosition(ToJolt(position));
		m_Lag = 0.0f;
	}

	glm::vec3 JoltWalker::GetBodyPosition() const { return FromJolt(JPH::Vec3(m_Character->GetPosition()) + m_Up * m_Character->GetCharacterPadding()); }

	void JoltWalker::Step(CharacterComponent& character, const Surroundings& around, float seconds)
	{
		using State = JPH::CharacterBase::EGroundState;
		const JPH::Vec3 gravity = around.Physics.GetGravity() * Within(character.GravityScale, 0.0f, 100.0f);
		const float pull = gravity.Length();
		if (pull > 1e-3f)
			m_Up = -gravity / pull;
		const float stepHeight = Within(character.StepHeight, 0.0f, 10.0f), acceleration = Within(character.Acceleration, 0.0f, 1e6f);
		const Filters filters(around);
		const auto refresh = [&] { m_Character->RefreshContacts(filters.Groups, filters.Layers, filters.Bodies, filters.Shapes, around.Scratch); };
		m_Frame.Velocity = JPH::Vec3::sZero();

		character.HasRoom = m_Character->GetShape() == m_Wanted;
		if (!character.HasRoom && m_Character->SetShape(m_Wanted, 0.03f, filters.Groups, filters.Layers, filters.Bodies, filters.Shapes, around.Scratch))
		{
			Make(around.Physics, *m_Wanted, JPH::Vec3(m_Character->GetPosition()), m_Character->GetRotation());
			m_Character->SetUp(m_Up);
			refresh();
			character.HasRoom = true;
		}
		JPH::CharacterVirtual& walker = *m_Character;
		const float slope = Within(character.MaxSlope, 0.0f, 1.55f), steepest = std::cos(slope);
		walker.SetUp(m_Up);
		walker.SetMass(Within(character.Mass, 0.001f, 1e6f));
		walker.SetMaxStrength(Within(character.Strength, 0.0f, 1e9f));
		walker.SetMaxSlopeAngle(slope);

		// What it wants
		const glm::vec3 asked = character.Move;
		const JPH::Vec3 wanted = std::isfinite(asked.x + asked.y + asked.z) ? Flat(ToJolt(asked)) : JPH::Vec3::sZero();
		m_SinceAsked = character.Jump ? 0.0f : m_SinceAsked + seconds;
		character.Jump = false;
		if (character.TurnSpeed > 0.0f && wanted.LengthSq() > 0.01f)
		{
			const JPH::Quat turned = walker.GetRotation();
			const JPH::Vec3 looks = Flat(turned * JPH::Vec3(0.0f, 0.0f, -1.0f));
			const float off = std::atan2(looks.Cross(wanted).Dot(m_Up), looks.Dot(wanted)), most = character.TurnSpeed * seconds;
			walker.SetRotation((JPH::Quat::sRotation(m_Up, std::clamp(off, -most, most)) * turned).Normalized());
		}

		// How fast it goes. What moves away from the ground doesn't stand on it any more, even if it is still near.
		walker.UpdateGroundVelocity();
		JPH::Vec3 carried = walker.GetGroundVelocity();
		const JPH::BodyID climbed = m_Climbs;
		const JPH::Body* step = !climbed.IsInvalid() ? around.Physics.GetBodyLockInterfaceNoLock().TryGetBody(climbed) : nullptr;
		const bool climbs = step && !walker.IsSupported() && wanted.Dot(m_ClimbPoint - JPH::Vec3(walker.GetPosition())) > 0.0f;
		if (climbs)
			carried = step->GetPointVelocity(m_ClimbPoint);
		m_Climbs = JPH::BodyID();
		// Its round foot rolls over the edge of each step. Only its rim still touches it then, and it would slip
		// off. It may stay for a moment, or as long as it gets any higher.
		const JPH::Vec3 touched = walker.GetGroundNormal(), normal = walker.IsSupported() ? SlopeAt(walker.GetGroundPosition(), touched, around, filters) : m_Up;
		const bool isOnEdge = walker.GetGroundState() == State::OnSteepGround && normal.Dot(m_Up) >= steepest && (m_SinceGround < OverEdges || (m_Rises && touched.Dot(wanted) < 0.0f));
		const bool isSameGround = climbs || (!m_StoodOn.IsInvalid() && m_StoodOn == walker.GetGroundBodyID());
		// Between steep slopes there is no ground, but no way further down either. Then it may try all it can.
		const bool isWedged = m_Wedged > 0.2f;
		const bool stands = climbs || isWedged || (walker.GetGroundState() == State::OnGround || isOnEdge) && normal.Dot(m_Up) > 0.01f && (isSameGround || (m_Velocity - carried).Dot(normal) < 0.3f);
		m_SinceGround = stands && !isOnEdge && !climbs ? 0.0f : m_SinceGround + seconds;
		if (walker.GetGroundState() == State::OnGround)
			m_Footing = JPH::Vec3(walker.GetGroundPosition());
		else if (isWedged)
			m_Footing = JPH::Vec3(walker.GetPosition());
		JPH::Vec3 velocity;
		if (stands)
		{
			// As fast up and down a slope as on flat ground
			const JPH::Vec3 along = MoveTowards(isSameGround ? m_Along : Flat(m_Velocity - carried), wanted, acceleration * seconds);
			velocity = carried + along - m_Up * (isWedged ? 0.5f : along.Dot(normal) / normal.Dot(m_Up)); // It falls as soon as it is free.
		}
		else
		{
			velocity = MoveTowards(Flat(m_Velocity), wanted, acceleration * Within(character.AirControl, 0.0f, 1.0f) * seconds) + m_Up * m_Velocity.Dot(m_Up) + gravity * seconds;
			const float fall = -velocity.Dot(m_Up);
			if (fall > FastestFall)
				velocity += m_Up * (fall - FastestFall);
			if (walker.GetGroundState() == State::OnSteepGround)
			{
				walker.SetLinearVelocity(velocity);
				velocity = walker.CancelVelocityTowardsSteepSlopes(velocity);
			}
		}
		const bool canJump = m_SinceGround <= std::max(character.JumpGrace, 0.0f) || isWedged;
		const bool jumps = canJump && m_SinceAsked <= std::max(character.JumpMemory, 0.0f) && character.JumpHeight > 0.0f && pull > 1e-3f;
		if (jumps)
		{
			// The speed that carries it exactly this high, in steps of this length
			const float speed = pull * (std::sqrt(0.25f * seconds * seconds + 2.0f * character.JumpHeight / pull) - 0.5f * seconds);
			velocity = Flat(velocity) + m_Up * (std::max(stands ? carried.Dot(m_Up) : 0.0f, 0.0f) + speed);
			m_SinceAsked = m_SinceGround = LongAgo;
		}

		// Where that takes it
		const JPH::RVec3 before = walker.GetPosition();
		if (stands)
			m_Frame.Velocity = carried;
		walker.SetLinearVelocity(velocity - m_Frame.Velocity);
		JPH::CharacterVirtual::ExtendedUpdateSettings steps;
		steps.mStickToFloorStepDown = stands && !jumps && !isWedged ? m_Up * -stepHeight : JPH::Vec3::sZero();
		steps.mWalkStairsStepUp = JPH::Vec3::sZero(); // StepUp does that.
		walker.ExtendedUpdate(seconds, gravity, steps, filters.Groups, filters.Layers, filters.Bodies, filters.Shapes, around.Scratch);
		if (stands && !jumps && stepHeight > 0.0f)
		{
			// Something held it up. What is left of its way points straight at that.
			const JPH::Vec3 wish = Flat(velocity - m_Frame.Velocity) * seconds, left = wish - Flat(JPH::Vec3(walker.GetPosition() - before));
			const bool isHeldUp = left.Length() > 0.02f * wish.Length() + 1e-4f && left.Dot(wish) > 0.0f;
			if (!(isHeldUp && StepUp(left, stepHeight, steepest, around, filters)) && climbs && !walker.IsSupported() && left.Dot(wish) < 0.9f * wish.LengthSq())
				m_Climbs = climbed; // Still getting closer to the edge
		}
		if (stands)
		{
			const JPH::Vec3 ride = carried * seconds;
			walker.SetPosition(walker.GetPosition() + ride);
			m_Footing += ride;
			m_ClimbPoint += ride;
		}
		const JPH::Vec3 really = JPH::Vec3(walker.GetPosition() - before) / seconds;
		m_Rises = (really - carried).Dot(m_Up) > 0.01f;
		m_Wedged = walker.GetGroundState() != State::OnGround && walker.GetGroundState() != State::InAir && !jumps && std::abs((really - carried).Dot(m_Up)) < 0.1f ? m_Wedged + seconds : 0.0f;
		const bool isOnGround = !jumps && (walker.GetGroundState() == State::OnGround || m_Wedged > 0.2f || !m_Climbs.IsInvalid() || (stands && walker.GetGroundState() == State::OnSteepGround && m_SinceGround < OverEdges));

		m_Contacts.clear();
		bool isPushing = false; // Something that could give way
		for (const JPH::CharacterContact& contact : walker.GetActiveContacts())
			if (contact.mHadCollision && !contact.mIsSensorB && !contact.mWasDiscarded && !contact.mBodyB.IsInvalid())
			{
				isPushing |= contact.mMotionTypeB == JPH::EMotionType::Dynamic && contact.mContactNormal.Dot(Flat(velocity - carried)) < 0.0f && contact.mContactNormal.Dot(m_Up) < 0.7f;
				m_Contacts.push_back({ contact.mBodyB, FromJolt(JPH::Vec3(contact.mPosition)), FromJolt(contact.mContactNormal), std::max((contact.mLinearVelocity + m_Frame.Velocity - velocity).Dot(contact.mContactNormal), 0.0f) });
			}

		// A step up or down: the picture catches up in about a tenth of a second.
		m_Lag *= std::exp(-14.0f * seconds);
		if (stands && !jumps)
		{
			// As far as it went beyond where it was going
			const float wentUp = really.Dot(m_Up), meantUp = velocity.Dot(m_Up);
			const float leap = (wentUp - std::clamp(wentUp, std::min(meantUp, 0.0f), std::max(meantUp, 0.0f))) * seconds;
			const float went = (really - carried).Dot(m_Up) * seconds;
			if (went * m_Lag < 0.0f) // It comes to where it is drawn anyway.
				m_Lag = std::copysign(std::max(std::abs(m_Lag) - std::abs(went), 0.0f), m_Lag);
			else if (std::abs(leap) > 0.01f)
				m_Lag = std::clamp(m_Lag + leap, -stepHeight, stepHeight);
		}

		// Whatever stopped it has taken its speed. Otherwise it would shoot off as soon as the wall ends.
		m_Frame.Velocity = JPH::Vec3::sZero();
		const JPH::Vec3 flat = Flat(really).LengthSq() < Flat(velocity).LengthSq() ? Flat(really) : Flat(velocity);
		float rise = velocity.Dot(m_Up);
		const float realRise = really.Dot(m_Up);
		if (!isOnGround)
			rise = rise > 0.0f ? std::clamp(realRise, 0.0f, rise) : std::clamp(realRise, rise, 0.0f);
		m_Velocity = flat + m_Up * rise;
		if (!isOnGround && walker.GetGroundState() == State::OnSteepGround) // The slope turns its fall into a slide.
			m_Velocity = really * std::min(velocity.Length() / std::max(really.Length(), 1e-6f), 1.0f);
		m_StoodOn = !stands || jumps ? JPH::BodyID() : walker.IsSupported() ? walker.GetGroundBodyID() : m_Climbs;
		// It leans into what it pushes: the more speed it wants, the harder it pushes, up to its strength.
		m_Along = Flat((isPushing ? velocity : m_Velocity) - carried);
		if (isOnGround && walker.IsSupported())
		{
			walker.UpdateGroundVelocity();
			const JPH::Vec3 ground = SlopeAt(walker.GetGroundPosition() + (stands ? carried * seconds : JPH::Vec3::sZero()), walker.GetGroundNormal(), around, filters);
			character.GroundNormal = FromJolt(ground);
			m_Velocity -= ground * std::min((m_Velocity - walker.GetGroundVelocity()).Dot(ground), 0.0f);
		}
		else
			character.GroundNormal = FromJolt(m_Up);

		character.IsOnGround = isOnGround;
		character.Velocity = FromJolt(m_Velocity);
		character.AirTime = isOnGround ? 0.0f : character.AirTime + seconds;
	}

} // namespace Pillar
