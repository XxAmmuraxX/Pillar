#include "FileDialog.h"
#include <Windows.h>
#include <commdlg.h>
#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include "Pillar/Application.h"
#include "Pillar/Logger.h"
#include <array>

namespace PillarEditor {

    namespace
    {
        std::optional<std::string> ToUtf8(const wchar_t* value)
        {
            const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr, 0, nullptr, nullptr);
            if (size == 0)
            {
                PIL_CORE_ERROR("Failed to convert selected file path to UTF-8: {0}", GetLastError());
                return std::nullopt;
            }

            std::string result(static_cast<size_t>(size), '\0');
            if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, &result[0], size, nullptr, nullptr) == 0)
            {
                PIL_CORE_ERROR("Failed to convert selected file path to UTF-8: {0}", GetLastError());
                return std::nullopt;
            }

            result.pop_back();
            return result;
        }

        void SetWindowOwner(OPENFILENAMEW& dialog)
        {
            GLFWwindow* glfwWindow = static_cast<GLFWwindow*>(Pillar::Application::Get().GetWindow().GetNativeWindow());
            dialog.hwndOwner = glfwWindow ? glfwGetWin32Window(glfwWindow) : nullptr;
        }
    }

    std::optional<std::string> FileDialog::OpenFile(const wchar_t* filter)
    {
        OPENFILENAMEW ofn{};
        std::array<wchar_t, 32768> selectedPath{};
        ofn.lStructSize = sizeof(ofn);
        
        SetWindowOwner(ofn);
        
        ofn.lpstrFile = selectedPath.data();
        ofn.nMaxFile = static_cast<DWORD>(selectedPath.size());
        ofn.lpstrFilter = filter;
        ofn.nFilterIndex = 1;
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

        if (GetOpenFileNameW(&ofn) == TRUE)
        {
            return ToUtf8(ofn.lpstrFile);
        }
        
        const DWORD error = CommDlgExtendedError();
        if (error != 0)
            PIL_CORE_ERROR("Open file dialog failed: {0}", error);
        return std::nullopt;
    }

    std::optional<std::string> FileDialog::SaveFile(const wchar_t* filter)
    {
        OPENFILENAMEW ofn{};
        std::array<wchar_t, 32768> selectedPath{};
        ofn.lStructSize = sizeof(ofn);
        
        SetWindowOwner(ofn);
        
        ofn.lpstrFile = selectedPath.data();
        ofn.nMaxFile = static_cast<DWORD>(selectedPath.size());
        ofn.lpstrFilter = filter;
        ofn.nFilterIndex = 1;
        ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
        
        // Set default extension
        ofn.lpstrDefExt = L"json";

        if (GetSaveFileNameW(&ofn) == TRUE)
        {
            return ToUtf8(ofn.lpstrFile);
        }
        
        const DWORD error = CommDlgExtendedError();
        if (error != 0)
            PIL_CORE_ERROR("Save file dialog failed: {0}", error);
        return std::nullopt;
    }

}
