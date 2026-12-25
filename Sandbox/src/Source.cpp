#include "Pillar.h"
#include "Pillar/EntryPoint.h"
#include "TopDownShooter/SwarmSlayerLayer.h"
#include "BenchmarkLayer.h"
#include "Cube3DDemoLayer.h"
#include "MatriarchDemoLayer.h"
#include "Physics3DDemoLayer.h"
#include "TrainingViewLayer.h"
#include "CreatureDemoLayer.h"
#include "WalkDemoLayer.h"
#include "PeopleDemoLayer.h"
#include "Platform/Environment.h"

// Demo Layers (commented out)
// #include "TopDownShooter/GameLayer.h"
// #include "PhysicsDemoLayer.h"
// #include "LightEntityPerfDemo.h"
// #include "HeavyEntityPerfDemo.h"
// #include "ExampleLayer.h"
// #include "RenderingDemoLayer.h"
// #include "ParticleSystemDemo.h"
// #include "ObjectPoolDemo.h"
// #include "AudioDemoLayer.h"
// #include "SceneDemoLayer.h"
// #include "ParticleEmitterDemo.h"
// #include "AnimationDemoLayer.h"
// #include "Lighting2DDemoLayer.h"
// #include "DemoMenuLayer.h"
// #include "Pillar/ImGuiLayer.h"

class Sandbox : public Pillar::Application
{
public:
	Sandbox()
	{
		const std::string demo = Pillar::ReadEnvironmentVariable("PILLAR_DEMO"); // cube, matriarch, physics, creatures, walk, people or training
		if (BenchmarkLayer::IsRequested())
			PushLayer(new BenchmarkLayer());
		else if (demo == "matriarch")
			PushLayer(new MatriarchDemoLayer());
		else if (demo == "physics")
			PushLayer(new Physics3DDemoLayer());
		else if (demo == "training")
			PushLayer(new TrainingViewLayer());
		else if (demo == "creatures")
			PushLayer(new CreatureDemoLayer());
		else if (demo == "walk")
			PushLayer(new WalkDemoLayer());
		else if (demo == "people")
			PushLayer(new PeopleDemoLayer());
		else if (demo == "cube")
			PushLayer(new Cube3DDemoLayer());
		else
			// SWARM SLAYER - Top-Down Shooter Game
			PushLayer(new Game::SwarmSlayerLayer());
	}

	~Sandbox()
	{
	}
};

Pillar::Application* Pillar::CreateApplication()
{
	return new Sandbox();
}



