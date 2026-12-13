#pragma once

#include "TagDeck.h"
#include "TagText.h"

#include <string>
#include <string_view>

namespace VariousNotificationTags::ImmersiveIdentity
{
    enum class SourceReason
    {
        kNone,
        kStructural,
        kPluginIdentity,
        kTagRepresentation,
        kFuzzyPluginToken
    };

    enum class TagMatchMode
    {
        kStructured,
        kAnyOccurrence
    };

    struct SourceMatch
    {
        SourceReason reason{ SourceReason::kNone };
        std::string matched;

        [[nodiscard]] explicit operator bool() const noexcept
        {
            return reason != SourceReason::kNone;
        }
    };

    struct InitializationResult
    {
        bool fuzzyEnabled{};
        bool tagAliasesLoaded{};
        bool deckIdentitiesLoaded{};
    };

    [[nodiscard]] InitializationResult Initialize(
        const VxTTagDeck::Deck& tagDeck,
        std::string_view tagAliases) noexcept;
    [[nodiscard]] SourceMatch MatchSource(
        std::string_view visibleText,
        std::string_view pluginName);
    [[nodiscard]] bool ContainsTagIdentity(
        std::string_view visibleText,
        std::string_view tagLabel,
        TagMatchMode mode = TagMatchMode::kAnyOccurrence);
    [[nodiscard]] std::string RenderMissingTags(
        std::string_view visibleText,
        std::string_view tag,
        std::string_view pluginName,
        TagMatchMode mode,
        VariousTagText::Style style);
    [[nodiscard]] const char* SourceReasonName(SourceReason reason) noexcept;
}
