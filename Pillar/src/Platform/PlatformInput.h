#pragma once
#include "Pillar/Input.h"
#include <utility>

// Internal contract implemented once per platform backend (e.g. Platform/Windows/WindowsInput.cpp).
// Pillar::Input owns frame snapshots and action bindings; backends only report raw device state.
namespace Pillar::PlatformInput
{
	bool IsKeyDown(int keycode);
	bool IsMouseButtonDown(int button);
	std::pair<float, float> GetMousePosition();

	// Returns scroll accumulated since the previous call and resets it.
	std::pair<float, float> ConsumeScrollDelta();

	void SetCursorMode(CursorMode mode);
	void SetMousePosition(float x, float y);
}
