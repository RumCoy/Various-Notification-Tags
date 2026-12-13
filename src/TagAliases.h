#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace VxTTagAliases
{
    struct ParseResult
    {
        std::vector<std::vector<std::string>> groups;
    };

    [[nodiscard]] ParseResult Parse(std::string_view source);
}
