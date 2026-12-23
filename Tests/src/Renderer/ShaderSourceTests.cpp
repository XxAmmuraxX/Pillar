#include <gtest/gtest.h>

#include "Pillar/Renderer/EngineShaders.h"
#include "Pillar/Renderer/ShaderSource.h"

#include <regex>
#include <sstream>
#include <string>

using namespace Pillar;

TEST(ShaderSourceTest, InjectsPreambleAfterVersionAndRestoresLineNumbers)
{
    const std::string source = "// header\n#version 450 core\nvoid main() {}\n";

    EXPECT_EQ(ShaderSource::InjectPreamble(source, "#define A 1"),
        "// header\n#version 450 core\n#define A 1\n#line 3\nvoid main() {}\n");
}

TEST(ShaderSourceTest, PrependsPreambleWhenThereIsNoVersionDirective)
{
    EXPECT_EQ(ShaderSource::InjectPreamble("void main() {}", "#define A 1\n"),
        "#define A 1\n#line 1\nvoid main() {}");
}

TEST(ShaderSourceTest, HandlesVersionOnTheLastLineWithoutNewline)
{
    EXPECT_EQ(ShaderSource::InjectPreamble("#version 450 core", "#define A 1\n"),
        "#version 450 core\n#define A 1\n#line 2\n");
}

TEST(ShaderSourceTest, EngineShadersUseOnlyPortableInterfaceDeclarations)
{
    const std::regex stageInterface(R"(^\s*(layout\s*\([^)]*\)\s*)?(flat\s+)?(in|out)\s+\w+\s+\w+)");
    const std::regex rawResource(R"(\buniform\b|\bbinding\s*=)");

    for (const auto& [name, stage, source] : EngineShaders)
    {
        std::istringstream lines(source);
        std::string line;
        int lineNumber = 0;
        while (std::getline(lines, line))
        {
            ++lineNumber;
            if (std::regex_search(line, stageInterface))
            {
                EXPECT_NE(line.find("layout(location"), std::string::npos)
                    << name << ":" << lineNumber << " needs an explicit location: " << line;
            }
            EXPECT_FALSE(std::regex_search(line, rawResource))
                << name << ":" << lineNumber << " must use PIL_* resource macros: " << line;
        }
    }
}
