#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace VariousNotificationTags::ImmersiveText
{
    enum class StructuralReason
    {
        kNone,
        kColon,
        kLeadingWrapper,
        kTrailingWrapper
    };

    [[nodiscard]] std::string PluginStem(std::string_view filename);
    [[nodiscard]] std::vector<std::string> IdentityTokens(std::string_view text);
    [[nodiscard]] bool IsStopWord(std::string_view token);
    [[nodiscard]] std::vector<std::string> FuzzyTokens(std::string_view text);

    [[nodiscard]] StructuralReason StructuralSuppression(std::string_view text);
    [[nodiscard]] const char* StructuralReasonName(StructuralReason reason) noexcept;

    [[nodiscard]] bool ContainsIdentity(
        std::string_view visibleText,
        std::string_view identity);
    [[nodiscard]] bool ContainsLabel(
        std::string_view visibleText,
        std::string_view label);
    [[nodiscard]] std::optional<std::string> FindAnyToken(
        std::string_view visibleText,
        const std::vector<std::string>& candidates);
    [[nodiscard]] bool ContainsAnyToken(
        std::string_view visibleText,
        const std::vector<std::string>& candidates);
}
