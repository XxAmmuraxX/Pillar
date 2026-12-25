#include "Stage.h"

#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/ECS/Components/Core/TagComponent.h"
#include "Pillar/ECS/Components/Core/TransformComponent.h"
#include "Pillar/ECS/Components/Physics/Collider3DComponent.h"
#include "Pillar/ECS/Components/Physics/Rigidbody3DComponent.h"

using namespace Pillar;

Stage::Stage()
{
	Physics.SetSmallSteps(5); // Someone who weighs twenty tons stands on things here.
	Physics.OnAttach(&Level);
	Creatures.OnAttach(&Level);
	Bodies.OnAttach(&Level);
	Effects.Init();
}

Stage::~Stage()
{
	Bodies.OnDetach();
	Creatures.OnDetach();
	Physics.OnDetach();
}

Entity Stage::AddBlock(const glm::vec3& middle, const glm::vec3& halfSize)
{
	Entity block = Level.CreateEntity("Block");
	block.GetComponent<TransformComponent>().Position = middle;
	block.AddComponent<Collider3DComponent>(Collider3DComponent::Box(halfSize));
	return block;
}

bool Stage::LoadStreet()
{
	HasStreet = Street.Load(Level, false);
	if (!HasStreet)
		return false;
	Effects.Backdrop->SetEnabled(true);
	AddBlock({ 0.0f, -1.0f, 0.0f }, { 400.0f, 1.0f, 400.0f }); // The road

	// The car is one thing of a ton and a half, with a few simple shapes. The other parts are only drawn.
	for (Entity entity : Level.GetEntityAndDescendants(Street.Models.back()))
	{
		const std::string& name = entity.GetComponent<TagComponent>().Tag;
		if (name.rfind("Sedan | 1978", 0) == 0)
			Car = entity;
	}
	if (Car)
	{
		auto& body = Car.AddComponent<Rigidbody3DComponent>();
		body.Mass = 1600.0f;
		body.LinearDamping = 0.4f;
		body.AngularDamping = 0.6f;
		auto& assets = AssetRegistry::Get();
		for (Entity part : Level.GetEntityAndDescendants(Car))
		{
			const std::string& name = part.GetComponent<TagComponent>().Tag;
			const bool isBody = name.find("Coachwork") != std::string::npos || name.find("Greenhouse") != std::string::npos, isTyre = name.find("tyre") != std::string::npos;
			if (!isBody && !isTyre || !part.HasComponent<MeshRendererComponent>())
				continue;
			const auto mesh = assets.GetMeshData(part.GetComponent<MeshRendererComponent>().MeshID);
			if (!mesh)
				continue;
			auto& collider = part.AddComponent<Collider3DComponent>(Pillar::SuggestCollider(*mesh));
			if (collider.UsesMesh())
				collider.Type = Collider3DType::Hull;
			collider.CategoryBits = LooseBit;
			collider.Friction = isTyre ? 0.9f : 0.4f;
		}
	}
	// Everything else is scenery, but for leaves and what is only painted far away.
	Street.MakeSolid();
	return true;
}

void Stage::Update(float dt)
{
	Physics.OnUpdate(dt);
	Creatures.OnUpdate(dt);
	Bodies.OnUpdate(dt);
	Level.OnUpdate(dt);
}

void Stage::Render(const SceneView& view)
{
	Effects.Backdrop->SetView(view, HasStreet);
	Effects.Render(Level, view, glm::vec4(0.02f, 0.02f, 0.03f, 1.0f));
}
