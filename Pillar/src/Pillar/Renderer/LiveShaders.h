#pragma once

#include "Pillar/Core.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Pillar {

    class Pipeline;
    class Shader;

    // For working on the light and the look of things: change a shader in its header, save, and the running program
    // draws with it a moment later. If it has a mistake, everything stays as it was, and the mistake is reported.
    //
    //   LiveShaders::WatchEngine("Pillar/src/Pillar/Renderer/EmbeddedShaders.h"); // Before the first shader is made
    //   ...
    //   if (const auto change = LiveShaders::Update()) // Between two frames
    //       Show(change->Error);
    //
    // Only the text of shaders can change this way. New constants or textures also need C++, and that has to be built.
    // Without a watched file this class does nothing.
    class PIL_API LiveShaders
    {
    public:
        // A shader as it was built into the program, and the name of the constant that holds it
        struct Source
        {
            std::string Name, Text;
        };

        // Looks at the header with the engine's own shaders. False if it can't be read.
        static bool WatchEngine(const std::filesystem::path& file);
        // Looks at another header with shaders, such as those of a game.
        static bool Watch(const std::filesystem::path& file, std::vector<Source> shaders);
        static void Stop();
        static bool IsWatching();

        struct Change
        {
            std::vector<std::string> Shaders; // Those with a new text
            size_t Pipelines = 0;             // How many were made again
            float Seconds = 0.0f;             // How long that took
            std::string Error;                // Empty if it worked. Otherwise nothing has changed.
        };
        // Has another look at the files, at most four times per second. Nothing if they are the same.
        static std::optional<Change> Update();
        // The same, right now
        static std::optional<Change> UpdateNow();

        // Finds every "constexpr const char* Name = ..." in C++ code, and puts its text together from the pieces: raw
        // and normal strings, and macros made of them.
        static std::map<std::string, std::string> Read(const std::string& code);

        // Shader::Create and Pipeline::Create use these.
        static const std::string& GetNewest(const std::string& text);
        static void Remember(const std::shared_ptr<Shader>& shader, const std::string& vertex, const std::string& fragment);
        static void Remember(const std::shared_ptr<Pipeline>& pipeline);
    };

}
