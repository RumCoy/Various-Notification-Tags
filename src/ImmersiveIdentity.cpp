#include "ImmersiveIdentity.h"

#include "EmbeddedData.h"
#include "ImmersiveText.h"
#include "TagAliases.h"
#include "TagText.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace VariousNotificationTags::ImmersiveIdentity
{
    namespace
    {
        using AliasGroup = std::vector<std::string>;
        using TagRepresentation = std::vector<std::string>;

        bool g_fuzzyEnabled = false;
        std::vector<AliasGroup> g_aliasGroups;
        std::unordered_map<std::string, std::size_t> g_aliasGroupByKey;
        std::unordered_map<std::string, std::vector<TagRepresentation>> g_pluginRepresentations;

        [[nodiscard]] std::string LowerPluginName(std::string_view value)
        {
            std::string lowered(value);
            std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            return lowered;
        }

        [[nodiscard]] std::string AliasKey(std::string_view value)
        {
            const auto tokens = ImmersiveText::IdentityTokens(value);
            std::string key;
            if (tokens.empty()) {
                key = LowerPluginName(value);
            } else {
                for (const auto& token : tokens) {
                    if (!key.empty()) {
                        key.push_back('\x1F');
                    }
                    key += token;
                }
            }

            bool inNumber = false;
            for (const unsigned char ch : value) {
                if (ch >= '0' && ch <= '9') {
                    if (!inNumber) {
                        key.push_back('\x1E');
                        inNumber = true;
                    }
                    key.push_back(static_cast<char>(ch));
                } else {
                    inNumber = false;
                }
            }
            return key;
        }

        [[nodiscard]] bool AddAliasGroup(const std::vector<std::string>& source)
        {
            AliasGroup group;
            std::unordered_set<std::string> keys;
            group.reserve(source.size());
            keys.reserve(source.size());

            for (const auto& term : source) {
                const auto key = AliasKey(term);
                if (key.empty() || !keys.insert(key).second) {
                    return false;
                }
                group.push_back(term);
            }
            if (group.size() < 2) {
                return false;
            }

            for (const auto& term : group) {
                if (g_aliasGroupByKey.contains(AliasKey(term))) {
                    return false;
                }
            }

            const auto groupIndex = g_aliasGroups.size();
            g_aliasGroups.push_back(std::move(group));
            for (const auto& term : g_aliasGroups.back()) {
                g_aliasGroupByKey.emplace(AliasKey(term), groupIndex);
            }
            return true;
        }

        [[nodiscard]] std::vector<std::string_view> EquivalentTerms(std::string_view seed)
        {
            std::vector<std::string_view> terms;
            if (seed.empty()) {
                return terms;
            }
            terms.push_back(seed);

            const auto seedKey = AliasKey(seed);
            const auto found = g_aliasGroupByKey.find(seedKey);
            if (found == g_aliasGroupByKey.end()) {
                return terms;
            }

            const auto& group = g_aliasGroups[found->second];
            terms.reserve(group.size() + 1);
            for (const auto& term : group) {
                if (AliasKey(term) != seedKey) {
                    terms.push_back(term);
                }
            }
            return terms;
        }

        [[nodiscard]] bool ContainsTagTerm(
            std::string_view visibleText,
            std::string_view term,
            TagMatchMode mode)
        {
            if (mode == TagMatchMode::kStructured) {
                return VariousTagText::ContainsLabel(
                    visibleText,
                    term,
                    VariousTagText::RedundancyMode::kStructured);
            }
            return VariousTagText::ContainsWrappedLabel(visibleText, term) ||
                   ImmersiveText::ContainsLabel(visibleText, term);
        }

        [[nodiscard]] std::optional<std::string> FindTagIdentity(
            std::string_view visibleText,
            std::string_view tagLabel,
            TagMatchMode mode)
        {
            for (const auto term : EquivalentTerms(tagLabel)) {
                if (ContainsTagTerm(visibleText, term, mode)) {
                    return std::string(term);
                }
            }
            return std::nullopt;
        }

        [[nodiscard]] std::optional<std::string> FindSourceIdentity(
            std::string_view visibleText,
            std::string_view identity)
        {
            for (const auto term : EquivalentTerms(identity)) {
                if (ImmersiveText::ContainsIdentity(visibleText, term)) {
                    return std::string(term);
                }
            }
            return std::nullopt;
        }

        [[nodiscard]] bool RepresentationPresent(
            std::string_view visibleText,
            const TagRepresentation& representation,
            TagMatchMode mode)
        {
            return !representation.empty() && std::all_of(
                representation.begin(), representation.end(), [visibleText, mode](const std::string& label) {
                    return FindTagIdentity(visibleText, label, mode).has_value();
                });
        }

        [[nodiscard]] std::string RepresentationName(const TagRepresentation& representation)
        {
            std::string name;
            for (const auto& label : representation) {
                if (!name.empty()) {
                    name += "][";
                }
                name += label;
            }
            return name;
        }

        [[nodiscard]] const std::vector<TagRepresentation>* FindRepresentations(
            std::string_view pluginName)
        {
            if (pluginName.empty()) {
                return nullptr;
            }
            const auto found = g_pluginRepresentations.find(LowerPluginName(pluginName));
            return found == g_pluginRepresentations.end() ? nullptr : &found->second;
        }

        [[nodiscard]] std::optional<std::string> FindFuzzyIdentity(
            std::string_view visibleText,
            const std::vector<std::string>& candidates)
        {
            if (const auto direct = ImmersiveText::FindAnyToken(visibleText, candidates)) {
                return direct;
            }

            for (const auto& candidate : candidates) {
                const auto equivalents = EquivalentTerms(candidate);
                for (std::size_t index = 1; index < equivalents.size(); ++index) {
                    if (ImmersiveText::ContainsLabel(visibleText, equivalents[index])) {
                        return std::string(equivalents[index]);
                    }
                }
            }
            return std::nullopt;
        }
    }

    InitializationResult Initialize(
        const VxTTagDeck::Deck& tagDeck,
        std::string_view tagAliases) noexcept
    {
        g_fuzzyEnabled = !EmbeddedData::GetEnglishStopWords().empty() &&
            !EmbeddedData::GetDomainStopWords().empty();
        g_aliasGroups.clear();
        g_aliasGroupByKey.clear();
        g_pluginRepresentations.clear();

        InitializationResult result{ .fuzzyEnabled = g_fuzzyEnabled };

        if (!tagAliases.empty()) {
            try {
                const auto parsed = VxTTagAliases::Parse(tagAliases);
                g_aliasGroups.reserve(parsed.groups.size());
                g_aliasGroupByKey.reserve(parsed.groups.size() * 2);
                bool accepted = true;
                for (const auto& group : parsed.groups) {
                    if (!AddAliasGroup(group)) {
                        accepted = false;
                        break;
                    }
                }
                if (accepted) {
                    result.tagAliasesLoaded = true;
                } else {
                    g_aliasGroups.clear();
                    g_aliasGroupByKey.clear();
                }
            } catch (...) {
                g_aliasGroups.clear();
                g_aliasGroupByKey.clear();
            }
        }

        try {
            const auto resolved = VxTTagDeck::Resolve(
                tagDeck, VxTTagDeck::Product::kNotification);

            std::unordered_map<std::string, std::vector<TagRepresentation>> representations;
            representations.reserve(resolved.rules.size());
            for (const auto& [pluginName, rule] : resolved.rules) {
                representations.insert_or_assign(pluginName, rule.tagRepresentations);
            }

            g_pluginRepresentations = std::move(representations);
            result.deckIdentitiesLoaded = true;
        } catch (...) {
            g_pluginRepresentations.clear();
        }

        return result;
    }

    SourceMatch MatchSource(
        std::string_view visibleText,
        std::string_view pluginName)
    {
        const auto structural = ImmersiveText::StructuralSuppression(visibleText);
        if (structural != ImmersiveText::StructuralReason::kNone) {
            return SourceMatch{
                .reason = SourceReason::kStructural,
                .matched = ImmersiveText::StructuralReasonName(structural)
            };
        }

        if (pluginName.empty()) {
            return {};
        }

        const auto pluginStem = ImmersiveText::PluginStem(pluginName);
        if (const auto matched = FindSourceIdentity(visibleText, pluginStem)) {
            return SourceMatch{
                .reason = SourceReason::kPluginIdentity,
                .matched = *matched
            };
        }

        if (const auto* representations = FindRepresentations(pluginName)) {
            for (const auto& representation : *representations) {
                if (RepresentationPresent(
                        visibleText, representation, TagMatchMode::kAnyOccurrence)) {
                    return SourceMatch{
                        .reason = SourceReason::kTagRepresentation,
                        .matched = RepresentationName(representation)
                    };
                }
            }
        }

        if (!g_fuzzyEnabled) {
            return {};
        }

        const auto fuzzyTokens = ImmersiveText::FuzzyTokens(pluginStem);
        if (const auto matched = FindFuzzyIdentity(visibleText, fuzzyTokens)) {
            return SourceMatch{
                .reason = SourceReason::kFuzzyPluginToken,
                .matched = *matched
            };
        }
        return {};
    }

    bool ContainsTagIdentity(
        std::string_view visibleText,
        std::string_view tagLabel,
        TagMatchMode mode)
    {
        return FindTagIdentity(visibleText, tagLabel, mode).has_value();
    }

    std::string RenderMissingTags(
        std::string_view visibleText,
        std::string_view tag,
        std::string_view pluginName,
        TagMatchMode mode,
        VariousTagText::Style style)
    {
        if (const auto* representations = FindRepresentations(pluginName)) {
            for (const auto& representation : *representations) {
                if (RepresentationPresent(visibleText, representation, mode)) {
                    return {};
                }
            }
        }

        std::string output;
        for (const auto label : VariousTagText::TagLabels(tag)) {
            if (!ContainsTagIdentity(visibleText, label, mode)) {
                VariousTagText::AppendRenderedLabel(output, label, style);
            }
        }
        return output;
    }

    const char* SourceReasonName(SourceReason reason) noexcept
    {
        switch (reason) {
        case SourceReason::kNone:
            return "none";
        case SourceReason::kStructural:
            return "structural";
        case SourceReason::kPluginIdentity:
            return "plugin-identity";
        case SourceReason::kTagRepresentation:
            return "tag-representation";
        case SourceReason::kFuzzyPluginToken:
            return "fuzzy-plugin-token";
        }
        return "unknown";
    }
}
