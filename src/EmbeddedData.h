#pragma once

#include <string_view>

namespace VariousNotificationTags::EmbeddedData
{
    [[nodiscard]] std::string_view GetTagDeck() noexcept;
    [[nodiscard]] std::string_view GetOfficialTagDeck() noexcept;
    [[nodiscard]] std::string_view GetTagAliases() noexcept;
    [[nodiscard]] std::string_view GetEnglishStopWords() noexcept;
    [[nodiscard]] std::string_view GetDomainStopWords() noexcept;
}
