#pragma once

#include <cstdlib>
#include <memory>
#include <string>

namespace Pillar {

    inline std::string ReadEnvironmentVariable(const char* name)
    {
#ifdef _MSC_VER
        char* value = nullptr;
        _dupenv_s(&value, nullptr, name);
        std::unique_ptr<char, decltype(&std::free)> storage(value, &std::free);
#else
        const char* value = std::getenv(name);
#endif
        return value ? value : "";
    }

}
