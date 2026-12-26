#pragma once

namespace Pillar {

	// How the scene looks after rain: porous things are darker, everything is smoother, and puddles stand on flat ground. It is
	// everywhere, except for materials with MaterialData::GetsWet at 0. A scene has only one of them.
	struct WetnessComponent
	{
		float Amount = 1.0f;     // 0 is dry, and 1 is soaked.
		float Puddles = 0.45f;   // How much of the ground is under water, from 0 to 1
		float PuddleSize = 3.0f; // From one to the next, in metres

		WetnessComponent() = default;
		WetnessComponent(const WetnessComponent&) = default;
	};

} // namespace Pillar
