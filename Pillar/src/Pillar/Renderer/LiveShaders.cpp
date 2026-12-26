#include "Pillar/Renderer/LiveShaders.h"

#include "Pillar/Logger.h"
#include "Pillar/Renderer/EngineShaders.h"
#include "Pillar/Renderer/Pipeline.h"
#include "Pillar/Renderer/Renderer.h"

#include <spdlog/sinks/base_sink.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <mutex>
#include <set>
#include <unordered_map>
#include <utility>

namespace Pillar {

    namespace {

        using Clock = std::chrono::steady_clock;

        struct File
        {
            std::filesystem::path Path;
            std::vector<LiveShaders::Source> Shaders;
            std::filesystem::file_time_type Modified{};
        };

        struct Made
        {
            std::weak_ptr<Shader> Program;
            ShaderText Text; // As it was built in
        };

        struct State
        {
            std::vector<File> Files;
            std::unordered_map<std::string, std::string> Newest; // From the text that was built in. Only those that differ
            std::unordered_map<const Shader*, Made> Shaders;
            std::vector<std::weak_ptr<Pipeline>> Pipelines;
            Clock::time_point NextLook{};
        };

        State& Get()
        {
            static State state;
            return state;
        }

        std::string ReadFile(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            text.erase(std::remove(text.begin(), text.end(), '\r'), text.end()); // Compilers do the same.
            return text;
        }

        // Writes down the errors that are logged while somebody wants to know them. It stays a part of the log, because
        // other threads may be writing to that at any time.
        class ErrorListener : public spdlog::sinks::base_sink<std::mutex>
        {
        public:
            void Start() { Take(true); }
            std::string Stop() { return Take(false); }

            static ErrorListener& Get()
            {
                static const auto listener = [] {
                    auto made = std::make_shared<ErrorListener>();
                    Logger::GetCoreLogger()->sinks().push_back(made);
                    return made;
                }();
                return *listener;
            }

        protected:
            void sink_it_(const spdlog::details::log_msg& message) override
            {
                if (m_Listens && message.level >= spdlog::level::err)
                    m_Text.append(message.payload.data(), message.payload.size()).append("\n");
            }
            void flush_() override {}

        private:
            std::string Take(bool listens)
            {
                const std::lock_guard lock(mutex_);
                m_Listens = listens;
                return std::exchange(m_Text, {});
            }

            std::string m_Text;
            bool m_Listens = false;
        };

        // Just enough of C++ to put strings together
        class Reader
        {
        public:
            explicit Reader(const std::string& code) : m_Code(code) {}

            std::map<std::string, std::string> Run()
            {
                bool startsLine = true;
                while (m_At < m_Code.size())
                {
                    const char c = m_Code[m_At];
                    if (c == '\n')
                        startsLine = true, ++m_At;
                    else if (std::isspace(static_cast<unsigned char>(c)))
                        ++m_At;
                    else if (SkipComment())
                        continue;
                    else if (c == '#' && startsLine)
                        ReadDirective();
                    else
                    {
                        startsLine = false;
                        if (IsWord(c))
                        {
                            const std::string word = ReadWord();
                            if (word == "R" && Peek() == '"')
                                ReadRaw();
                            else if (word == "constexpr")
                                ReadConstant();
                        }
                        else if (c == '"')
                            ReadString();
                        else if (c == '\'')
                            SkipCharacter();
                        else
                            ++m_At;
                    }
                }
                return std::move(m_Constants);
            }

        private:
            static bool IsWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
            char Peek(size_t ahead = 0) const { return m_At + ahead < m_Code.size() ? m_Code[m_At + ahead] : '\0'; }

            std::string ReadWord()
            {
                const size_t start = m_At;
                while (IsWord(Peek()))
                    ++m_At;
                return m_Code.substr(start, m_At - start);
            }

            bool SkipComment()
            {
                if (Peek() != '/' || (Peek(1) != '/' && Peek(1) != '*'))
                    return false;
                const bool isLine = Peek(1) == '/';
                const size_t end = m_Code.find(isLine ? "\n" : "*/", m_At + 2);
                m_At = end == std::string::npos ? m_Code.size() : isLine ? end : end + 2;
                return true;
            }

            void SkipCharacter()
            {
                for (++m_At; m_At < m_Code.size() && Peek() != '\'' && Peek() != '\n'; ++m_At)
                    if (Peek() == '\\')
                        ++m_At;
                ++m_At;
            }

            // After the R
            std::string ReadRaw()
            {
                const size_t open = m_Code.find('(', m_At);
                if (open == std::string::npos)
                    return m_At = m_Code.size(), std::string();
                const std::string end = ")" + m_Code.substr(m_At + 1, open - m_At - 1) + "\"";
                const size_t close = m_Code.find(end, open);
                const std::string text = m_Code.substr(open + 1, close == std::string::npos ? close : close - open - 1);
                m_At = close == std::string::npos ? m_Code.size() : close + end.size();
                return text;
            }

            std::string ReadString()
            {
                std::string text;
                for (++m_At; m_At < m_Code.size() && Peek() != '"' && Peek() != '\n'; ++m_At)
                {
                    if (Peek() != '\\')
                    {
                        text += Peek();
                        continue;
                    }
                    ++m_At;
                    text += Peek() == 'n' ? '\n' : Peek() == 't' ? '\t' : Peek();
                }
                ++m_At;
                return text;
            }

            // Pieces up to a semicolon, or to the end of the line for a macro
            std::string ReadPieces(bool isMacro)
            {
                std::string text;
                while (m_At < m_Code.size())
                {
                    const char c = Peek();
                    if (c == '\n' && isMacro)
                        break;
                    if (c == '\\' && Peek(1) == '\n')
                        m_At += 2;
                    else if (SkipComment())
                        continue;
                    else if (c == ';' && !isMacro)
                        break;
                    else if (c == '"')
                        text += ReadString();
                    else if (IsWord(c))
                    {
                        const std::string word = ReadWord();
                        if (word == "R" && Peek() == '"')
                            text += ReadRaw();
                        else if (const auto macro = m_Macros.find(word); macro != m_Macros.end())
                            text += macro->second;
                        else if (const auto constant = m_Constants.find(word); constant != m_Constants.end())
                            text += constant->second;
                    }
                    else
                        ++m_At;
                }
                return text;
            }

            void SkipSpaces()
            {
                while (Peek() == ' ' || Peek() == '\t')
                    ++m_At;
            }

            void ReadDirective()
            {
                ++m_At;
                SkipSpaces();
                const std::string kind = ReadWord();
                SkipSpaces();
                const std::string name = ReadWord();
                if (kind == "undef")
                    m_Macros.erase(name);
                const std::string text = ReadPieces(true);
                if (kind == "define")
                    m_Macros[name] = text;
            }

            void ReadConstant()
            {
                // const char* Name =
                const size_t end = m_Code.find_first_of("=;({", m_At);
                if (end == std::string::npos || m_Code[end] != '=')
                    return;
                const std::string before = m_Code.substr(m_At, end - m_At);
                if (before.find("char") == std::string::npos)
                    return;
                size_t last = before.find_last_not_of(" \t\n[]");
                if (last == std::string::npos)
                    return;
                size_t first = last;
                while (first > 0 && IsWord(before[first - 1]))
                    --first;
                m_At = end + 1;
                std::string text = ReadPieces(false);
                m_Constants[before.substr(first, last - first + 1)] = std::move(text);
            }

            const std::string& m_Code;
            size_t m_At = 0;
            std::map<std::string, std::string> m_Macros, m_Constants;
        };

        // What the files say now, for every shader that isn't as it was built in
        std::unordered_map<std::string, std::string> FindNewest(const std::vector<File>& files)
        {
            std::unordered_map<std::string, std::string> newest;
            for (const File& file : files)
            {
                const auto texts = LiveShaders::Read(ReadFile(file.Path));
                for (const auto& [name, builtIn] : file.Shaders)
                    if (const auto text = texts.find(name); text != texts.end() && text->second != builtIn && !text->second.empty())
                        newest[builtIn] = text->second;
            }
            return newest;
        }

        std::filesystem::file_time_type GetTime(const std::filesystem::path& path)
        {
            std::error_code error;
            const auto time = std::filesystem::last_write_time(path, error);
            return error ? std::filesystem::file_time_type{} : time;
        }

    }

    std::map<std::string, std::string> LiveShaders::Read(const std::string& code)
    {
        return Reader(code).Run();
    }

    bool LiveShaders::WatchEngine(const std::filesystem::path& file)
    {
        std::vector<Source> shaders;
        for (const EngineShader& shader : EngineShaders)
            shaders.push_back({ shader.Name, shader.Source });
        return Watch(file, std::move(shaders));
    }

    bool LiveShaders::Watch(const std::filesystem::path& file, std::vector<Source> shaders)
    {
        const auto time = GetTime(file);
        if (time == std::filesystem::file_time_type{})
        {
            PIL_CORE_WARN("There is no file '{}' with shaders to watch", file.u8string());
            return false;
        }
        ErrorListener::Get();
        auto& state = Get();
        state.Files.push_back({ file, std::move(shaders), time });
        // The file may already be newer than the program.
        state.Newest = FindNewest(state.Files);
        return true;
    }

    void LiveShaders::Stop()
    {
        Get() = {};
    }

    bool LiveShaders::IsWatching()
    {
        return !Get().Files.empty();
    }

    const std::string& LiveShaders::GetNewest(const std::string& text)
    {
        const auto& newest = Get().Newest;
        const auto found = newest.find(text);
        return found == newest.end() ? text : found->second;
    }

    void LiveShaders::Remember(const std::shared_ptr<Shader>& shader, const ShaderText& text)
    {
        if (IsWatching() && shader)
            Get().Shaders[shader.get()] = { shader, text };
    }

    void LiveShaders::Remember(const std::shared_ptr<Pipeline>& pipeline)
    {
        if (IsWatching() && pipeline)
            Get().Pipelines.push_back(pipeline);
    }

    std::optional<LiveShaders::Change> LiveShaders::Update()
    {
        auto& state = Get();
        const auto now = Clock::now();
        if (state.Files.empty() || now < state.NextLook)
            return std::nullopt;
        state.NextLook = now + std::chrono::milliseconds(250);
        return UpdateNow();
    }

    std::optional<LiveShaders::Change> LiveShaders::UpdateNow()
    {
        auto& state = Get();
        bool isNew = false;
        for (File& file : state.Files)
        {
            const auto time = GetTime(file.Path);
            isNew |= time != file.Modified && time != std::filesystem::file_time_type{};
            file.Modified = time;
        }
        if (!isNew)
            return std::nullopt;

        const auto start = Clock::now();
        auto newest = FindNewest(state.Files);
        std::set<std::string> changed; // Texts that were built in
        for (const auto& [builtIn, text] : newest)
            if (const auto before = state.Newest.find(builtIn); before == state.Newest.end() || before->second != text)
                changed.insert(builtIn);
        for (const auto& [builtIn, text] : state.Newest)
            if (!newest.count(builtIn)) // Is as it was built in again
                changed.insert(builtIn);
        if (changed.empty())
            return std::nullopt;

        Change change;
        for (const File& file : state.Files)
            for (const auto& [name, builtIn] : file.Shaders)
                if (changed.count(builtIn))
                    change.Shaders.push_back(name);

        // First make all of them, and only then use any. The shaders that nobody draws with yet are not tried.
        const auto forget = [](auto& list, const auto& isGone) { list.erase(std::remove_if(list.begin(), list.end(), isGone), list.end()); };
        forget(state.Pipelines, [](const std::weak_ptr<Pipeline>& pipeline) { return pipeline.expired(); });
        for (auto made = state.Shaders.begin(); made != state.Shaders.end();)
            made = made->second.Program.expired() ? state.Shaders.erase(made) : std::next(made);

        auto before = std::exchange(state.Newest, std::move(newest));
        std::unordered_map<const Shader*, std::shared_ptr<Shader>> shaders;
        std::vector<std::pair<std::shared_ptr<Pipeline>, std::shared_ptr<Pipeline>>> pipelines;
        {
            ErrorListener::Get().Start();
            bool worked = true;
            const auto old = state.Pipelines; // Those that are made now add themselves to the list.
            for (const auto& weak : old)
            {
                const auto pipeline = weak.lock();
                const Shader* program = pipeline->GetSpecification().ShaderProgram.get();
                const auto made = state.Shaders.find(program);
                if (made == state.Shaders.end())
                    continue;
                const ShaderText text = made->second.Text; // Making a shader changes the list.
                if (!changed.count(text.Vertex) && !changed.count(text.Control) && !changed.count(text.Evaluation) && !changed.count(text.Fragment))
                    continue;
                auto& shader = shaders[program];
                if (!shader)
                    shader = Shader::Create(text);
                PipelineSpecification spec = pipeline->GetSpecification();
                spec.ShaderProgram = shader;
                auto next = shader ? Pipeline::Create(spec) : nullptr;
                if (!next)
                {
                    worked = false;
                    break;
                }
                pipelines.push_back({ pipeline, std::move(next) });
            }
            std::string errors = ErrorListener::Get().Stop();
            if (!worked)
            {
                change.Error = std::move(errors);
                if (change.Error.empty())
                    change.Error = "The shader can't be used";
                state.Newest = std::move(before);
            }
        }
        if (change.Error.empty())
            for (auto& [pipeline, next] : pipelines)
                pipeline->Exchange(*next);
        change.Pipelines = change.Error.empty() ? pipelines.size() : 0;
        change.Seconds = std::chrono::duration<float>(Clock::now() - start).count();
        if (change.Error.empty())
            PIL_CORE_INFO("{} shaders changed, and {} pipelines were made again in {:.2f} s", change.Shaders.size(), change.Pipelines, change.Seconds);
        return change;
    }

}
