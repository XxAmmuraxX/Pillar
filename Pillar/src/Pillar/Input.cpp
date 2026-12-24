#include "Pillar/Input.h"
#include "Pillar/KeyCodes.h"
#include "Platform/PlatformInput.h"
#include <array>
#include <unordered_map>
#include <vector>

namespace Pillar {

namespace
{
    constexpr int MaxKeys = PIL_KEY_LAST + 1;
    constexpr int MaxMouseButtons = PIL_MOUSE_BUTTON_LAST + 1;

    struct ActionBinding
    {
        std::vector<int> Keys;
        std::vector<int> MouseButtons;
    };

    std::array<bool, MaxKeys> s_KeyCurrent{};
    std::array<bool, MaxKeys> s_KeyPrevious{};
    std::array<bool, MaxMouseButtons> s_MouseCurrent{};
    std::array<bool, MaxMouseButtons> s_MousePrevious{};

    std::pair<float, float> s_MousePosition{ 0.0f, 0.0f };
    std::pair<float, float> s_LastMousePosition{ 0.0f, 0.0f };
    std::pair<float, float> s_MouseDelta{ 0.0f, 0.0f };
    std::pair<float, float> s_ScrollDelta{ 0.0f, 0.0f };
    bool s_MouseInitialized = false;

    CursorMode s_CursorMode = CursorMode::Normal;
    std::unordered_map<std::string, ActionBinding> s_ActionBindings;

    bool IsValidKey(int keycode)
    {
        return keycode >= 0 && keycode < MaxKeys;
    }

    bool IsValidMouseButton(int button)
    {
        return button >= 0 && button < MaxMouseButtons;
    }
}

void Input::ResetWindowState()
{
    // Input snapshots belong to one window. Preserve the user's action bindings.
    s_KeyCurrent = {};
    s_KeyPrevious = {};
    s_MouseCurrent = {};
    s_MousePrevious = {};
    s_MousePosition = {};
    s_LastMousePosition = {};
    s_MouseDelta = {};
    s_ScrollDelta = {};
    s_MouseInitialized = false;
    s_CursorMode = CursorMode::Normal;
    PlatformInput::ConsumeScrollDelta();
}

void Input::OnUpdate()
{
    s_KeyPrevious = s_KeyCurrent;
    s_MousePrevious = s_MouseCurrent;

    s_KeyCurrent.fill(false);
    for (int key = PIL_KEY_SPACE; key <= PIL_KEY_LAST; ++key)
        s_KeyCurrent[key] = PlatformInput::IsKeyDown(key);

    for (int button = 0; button <= PIL_MOUSE_BUTTON_LAST; ++button)
        s_MouseCurrent[button] = PlatformInput::IsMouseButtonDown(button);

    std::pair<float, float> currentPos = PlatformInput::GetMousePosition();
    if (!s_MouseInitialized)
    {
        s_MouseInitialized = true;
        s_LastMousePosition = currentPos;
    }
    s_MouseDelta = { currentPos.first - s_LastMousePosition.first, currentPos.second - s_LastMousePosition.second };
    s_LastMousePosition = currentPos;
    s_MousePosition = currentPos;

    s_ScrollDelta = PlatformInput::ConsumeScrollDelta();
}

bool Input::IsKeyDown(int keycode)
{
    return IsValidKey(keycode) ? s_KeyCurrent[keycode] : false;
}

bool Input::IsKeyPressed(int keycode)
{
    return IsKeyDown(keycode);
}

bool Input::IsKeyJustPressed(int keycode)
{
    return IsValidKey(keycode) ? (s_KeyCurrent[keycode] && !s_KeyPrevious[keycode]) : false;
}

bool Input::IsKeyJustReleased(int keycode)
{
    return IsValidKey(keycode) ? (!s_KeyCurrent[keycode] && s_KeyPrevious[keycode]) : false;
}

bool Input::IsMouseButtonDown(int button)
{
    return IsValidMouseButton(button) ? s_MouseCurrent[button] : false;
}

bool Input::IsMouseButtonPressed(int button)
{
    return IsMouseButtonDown(button);
}

bool Input::IsMouseButtonJustPressed(int button)
{
    return IsValidMouseButton(button) ? (s_MouseCurrent[button] && !s_MousePrevious[button]) : false;
}

bool Input::IsMouseButtonJustReleased(int button)
{
    return IsValidMouseButton(button) ? (!s_MouseCurrent[button] && s_MousePrevious[button]) : false;
}

std::pair<float, float> Input::GetMousePosition()
{
    return s_MousePosition;
}

std::pair<float, float> Input::GetMouseDelta()
{
    return s_MouseDelta;
}

std::pair<float, float> Input::GetScrollDelta()
{
    return s_ScrollDelta;
}

float Input::GetMouseX()
{
    return s_MousePosition.first;
}

float Input::GetMouseY()
{
    return s_MousePosition.second;
}

void Input::SetCursorMode(CursorMode mode)
{
    PlatformInput::SetCursorMode(mode);
    s_CursorMode = mode;
}

CursorMode Input::GetCursorMode()
{
    return s_CursorMode;
}

void Input::SetMousePosition(float x, float y)
{
    PlatformInput::SetMousePosition(x, y);
    s_MousePosition = { x, y };
    s_LastMousePosition = s_MousePosition;
    s_MouseDelta = { 0.0f, 0.0f };
    s_MouseInitialized = true;
}

void Input::BindAction(const std::string& actionName, std::initializer_list<int> keys, std::initializer_list<int> mouseButtons)
{
    ActionBinding binding;
    binding.Keys.assign(keys);
    binding.MouseButtons.assign(mouseButtons);
    s_ActionBindings[actionName] = std::move(binding);
}

void Input::UnbindAction(const std::string& actionName)
{
    s_ActionBindings.erase(actionName);
}

bool Input::IsActionDown(const std::string& actionName)
{
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end())
        return false;
    for (int key : it->second.Keys)
    {
        if (IsKeyDown(key))
            return true;
    }
    for (int button : it->second.MouseButtons)
    {
        if (IsMouseButtonDown(button))
            return true;
    }
    return false;
}

bool Input::IsActionPressed(const std::string& actionName)
{
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end())
        return false;
    for (int key : it->second.Keys)
    {
        if (IsKeyJustPressed(key))
            return true;
    }
    for (int button : it->second.MouseButtons)
    {
        if (IsMouseButtonJustPressed(button))
            return true;
    }
    return false;
}

bool Input::IsActionReleased(const std::string& actionName)
{
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end())
        return false;
    for (int key : it->second.Keys)
    {
        if (IsKeyJustReleased(key))
            return true;
    }
    for (int button : it->second.MouseButtons)
    {
        if (IsMouseButtonJustReleased(button))
            return true;
    }
    return false;
}

}