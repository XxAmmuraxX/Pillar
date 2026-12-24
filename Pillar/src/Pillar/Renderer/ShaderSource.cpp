#include "Pillar/Renderer/ShaderSource.h"

#include <algorithm>

namespace Pillar::ShaderSource {

    std::string InjectPreamble(std::string_view source, std::string_view preamble)
    {
        size_t insertAt = 0;
        size_t nextLine = 1;

        const size_t versionPos = source.find("#version");
        if (versionPos != std::string_view::npos)
        {
            const size_t lineEnd = source.find('\n', versionPos);
            insertAt = lineEnd == std::string_view::npos ? source.size() : lineEnd + 1;
            nextLine = static_cast<size_t>(std::count(source.begin(), source.begin() + versionPos, '\n')) + 2;
        }

        std::string result;
        result.reserve(source.size() + preamble.size() + 32);
        result.append(source.substr(0, insertAt));
        if (insertAt > 0 && result.back() != '\n')
            result.push_back('\n');
        result.append(preamble);
        if (!preamble.empty() && preamble.back() != '\n')
            result.push_back('\n');
        result.append("#line ").append(std::to_string(nextLine)).push_back('\n');
        result.append(source.substr(insertAt));
        return result;
    }

}
