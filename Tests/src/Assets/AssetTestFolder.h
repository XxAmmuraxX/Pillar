#pragma once
// A temporary asset folder that deletes itself, and a way to read what was logged.

#include <gtest/gtest.h>

#include "Pillar/Assets/AssetMeta.h"
#include "Pillar/Assets/AssetRegistry.h"
#include "Pillar/Logger.h"

#include <spdlog/sinks/ostream_sink.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace AssetTests {

    // Collects the engine's log lines while it is alive.
    class LogCapture
    {
    public:
        LogCapture() : m_Sink(std::make_shared<spdlog::sinks::ostream_sink_mt>(m_Text))
        {
            if (!Pillar::Logger::GetCoreLogger())
                Pillar::Logger::Init();
            m_Sink->set_pattern("%l %v");
            Pillar::Logger::GetCoreLogger()->sinks().push_back(m_Sink);
        }

        ~LogCapture()
        {
            auto& sinks = Pillar::Logger::GetCoreLogger()->sinks();
            sinks.erase(std::remove(sinks.begin(), sinks.end(), m_Sink), sinks.end());
        }

        // How many lines contain the text.
        int Count(const std::string& text) const
        {
            std::istringstream lines(m_Text.str());
            int count = 0;
            for (std::string line; std::getline(lines, line);)
                count += line.find(text) != std::string::npos;
            return count;
        }

        // Warnings and errors.
        int CountProblems() const { return Count("warning ") + Count("error "); }
        std::string GetText() const { return m_Text.str(); }

    private:
        std::ostringstream m_Text;
        std::shared_ptr<spdlog::sinks::ostream_sink_mt> m_Sink;
    };

    class AssetFolderTest : public ::testing::Test
    {
    protected:
        LogCapture Log;
        std::filesystem::path Base; // Holds everything a test writes
        std::filesystem::path Root; // The asset folder
        Pillar::AssetRegistry& Registry = Pillar::AssetRegistry::Get();

        void SetUp() override
        {
            const auto* test = ::testing::UnitTest::GetInstance()->current_test_info();
            Base = std::filesystem::temp_directory_path() / "PillarAssetTests" / Pillar::AssetID::Generate().ToString();
            Root = Base / "assets";
            std::filesystem::create_directories(Root);
            ASSERT_TRUE(std::filesystem::exists(Root)) << test->name();
        }

        void TearDown() override
        {
            Registry.Close();
            std::error_code error;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(Base, error))
                std::filesystem::permissions(entry.path(), std::filesystem::perms::all, error);
            std::filesystem::remove_all(Base, error);
            EXPECT_FALSE(std::filesystem::exists(Base));
            std::filesystem::remove(Base.parent_path(), error); // Only when no other test uses it
        }

        std::filesystem::path File(const std::string& path) const { return Root / std::filesystem::u8path(path); }
        bool Exists(const std::string& path) const { return std::filesystem::exists(File(path)); }

        void Write(const std::string& path, const std::string& text) const
        {
            std::filesystem::create_directories(File(path).parent_path());
            std::ofstream(File(path), std::ios::binary) << text;
        }

        std::string Read(const std::string& path) const
        {
            std::ifstream in(File(path), std::ios::binary);
            return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        }

        void SetReadOnly(const std::string& path, bool readOnly) const
        {
            // Windows only has one such flag, and it follows all three bits together.
            using std::filesystem::perms;
            std::filesystem::permissions(File(path), perms::owner_write | perms::group_write | perms::others_write,
                readOnly ? std::filesystem::perm_options::remove : std::filesystem::perm_options::add);
        }

        // An asset with a .meta file holding this ID.
        Pillar::AssetID Add(const std::string& path, uint64_t id, const std::string& content = "content") const
        {
            Write(path, content);
            Pillar::AssetMeta meta;
            meta.ID = Pillar::AssetID(id);
            meta.Type = Pillar::GetAssetTypeFromName(File(path));
            EXPECT_TRUE(Pillar::SaveAssetMeta(File(path), meta));
            return meta.ID;
        }

        Pillar::AssetID MetaID(const std::string& path) const
        {
            const auto meta = Pillar::LoadAssetMeta(File(path));
            return meta ? meta->ID : Pillar::AssetID();
        }

        // Every file under the root with its content, to check that nothing changed.
        std::string Snapshot() const
        {
            std::vector<std::string> files;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(Root))
            {
                const std::string path = entry.path().lexically_relative(Root).generic_u8string();
                files.push_back(entry.is_directory() ? path + "/" : path + "=" + Read(path));
            }
            std::sort(files.begin(), files.end());
            std::string text;
            for (const auto& file : files)
                text += file + "\n";
            return text;
        }
    };

}
