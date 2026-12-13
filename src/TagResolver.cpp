#include "TagResolver.h"

#include "Config.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

using namespace std::literals;

namespace VariousNotificationTags::TagResolver
{
    namespace
    {
        [[nodiscard]] constexpr char LowerAscii(char ch)
        {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + ('a' - 'A')) : ch;
        }

        [[nodiscard]] bool EqualsIgnoreCase(std::string_view left, std::string_view right)
        {
            if (left.size() != right.size()) {
                return false;
            }
            for (std::size_t index = 0; index < left.size(); ++index) {
                if (LowerAscii(left[index]) != LowerAscii(right[index])) {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] std::string PluginFallbackTag(std::string_view filename)
        {
            if (filename.empty()) {
                return {};
            }
            const auto extension = filename.find_last_of('.');
            const auto basename = filename.substr(0, extension);
            return basename.empty() ? std::string{} : std::string{ basename };
        }

        struct Candidate
        {
            const FormOrigin::Identity* identity{};
            std::string_view basis;
        };

        [[nodiscard]] bool RuleApplies(const Rule& rule, const FormOrigin::Identity& identity)
        {
            return rule.Allows(identity.localFormID, identity.localFormIDIsLight);
        }
    }

    Decision Evaluate(const Attribution::Decision& attribution)
    {
        const auto& config = Config::GetSingleton();
        if (!config.Enabled()) {
            return { Action::kPassConfig, {}, {}, "disabled" };
        }
        if (attribution.status != Attribution::Status::kAttributed || !attribution.provenance) {
            return { Action::kPassUnattributed, {}, {}, "unattributed" };
        }

        const auto& provenance = *attribution.provenance;
        const bool samePlugin = EqualsIgnoreCase(
            provenance.winner.filename, provenance.origin.filename);
        const bool winnerOfficial = !provenance.winner.filename.empty() &&
            config.IsOfficialPlugin(provenance.winner.filename);
        const bool originOfficial = !provenance.origin.filename.empty() &&
            config.IsOfficialPlugin(provenance.origin.filename);

        std::array<Candidate, 2> thirdPartyCandidates{};
        std::size_t thirdPartyCount = 0;
        if (!provenance.winner.filename.empty() && !winnerOfficial) {
            thirdPartyCandidates[thirdPartyCount++] = Candidate{
                &provenance.winner,
                samePlugin ? "winner"sv : "winner-override"sv
            };
        }
        if (!samePlugin && !provenance.origin.filename.empty() && !originOfficial) {
            thirdPartyCandidates[thirdPartyCount++] = Candidate{
                &provenance.origin,
                "origin-fallback"sv
            };
        }

        const bool pluginNameFallbackEnabled = config.PluginNameFallbackEnabled();
        if (thirdPartyCount > 0) {
            for (std::size_t index = 0; index < thirdPartyCount; ++index) {
                const auto& candidate = thirdPartyCandidates[index];
                const auto* rule = config.FindRule(candidate.identity->filename);
                if (rule && RuleApplies(*rule, *candidate.identity) && !rule->tagEnabled) {
                    return {
                        Action::kPassConfig,
                        {},
                        candidate.identity->filename,
                        std::string(candidate.basis) + "-config-veto"
                    };
                }
            }

            Decision configured;
            for (std::size_t index = 0; index < thirdPartyCount; ++index) {
                const auto& candidate = thirdPartyCandidates[index];
                const auto* rule = config.FindRule(candidate.identity->filename);
                if (!rule || !RuleApplies(*rule, *candidate.identity) || rule->tag.empty() ||
                    (rule->requiresPluginNameFallback && (!pluginNameFallbackEnabled || !configured.tag.empty()))) {
                    continue;
                }
                configured = {
                    Action::kTag,
                    rule->tag,
                    candidate.identity->filename,
                    std::string(candidate.basis) + "-config"
                };
                if (!rule->requiresPluginNameFallback) break;
            }
            if (!configured.tag.empty()) return configured;

            if (pluginNameFallbackEnabled) {
                for (std::size_t index = 0; index < thirdPartyCount; ++index) {
                    const auto& candidate = thirdPartyCandidates[index];
                    const auto* rule = config.FindRule(candidate.identity->filename);
                    if (rule && !RuleApplies(*rule, *candidate.identity)) {
                        continue;
                    }
                    auto tag = PluginFallbackTag(candidate.identity->filename);
                    if (tag.empty()) {
                        continue;
                    }
                    return {
                        Action::kTag,
                        std::move(tag),
                        candidate.identity->filename,
                        std::string(candidate.basis) + "-plugin-fallback"
                    };
                }
            }

            return { Action::kPassConfig, {}, {}, "third-party-no-tag" };
        }

        const FormOrigin::Identity* officialIdentity = nullptr;
        if (!provenance.origin.filename.empty() && originOfficial) {
            officialIdentity = &provenance.origin;
        } else if (!provenance.winner.filename.empty() && winnerOfficial) {
            officialIdentity = &provenance.winner;
        }
        if (!officialIdentity) {
            return { Action::kPassConfig, {}, {}, "no-tag" };
        }

        const auto* officialRule = config.FindRule(officialIdentity->filename);
        if (officialRule && RuleApplies(*officialRule, *officialIdentity) && !officialRule->tagEnabled) {
            return {
                Action::kPassConfig,
                {},
                officialIdentity->filename,
                "official-config-veto"
            };
        }
        if (!config.OfficialContentTagsEnabled()) {
            return { Action::kPassOfficial, {}, {}, "official-disabled" };
        }
        if (officialRule && RuleApplies(*officialRule, *officialIdentity) && !officialRule->tag.empty() &&
            (!officialRule->requiresPluginNameFallback || pluginNameFallbackEnabled)) {
            return {
                Action::kTag,
                officialRule->tag,
                officialIdentity->filename,
                "official-config"
            };
        }
        return { Action::kPassOfficial, {}, {}, "official-no-tag" };
    }

    std::string_view ActionName(Action action)
    {
        switch (action) {
        case Action::kTag:
            return "tag"sv;
        case Action::kPassUnattributed:
            return "pass-unattributed"sv;
        case Action::kPassOfficial:
            return "pass-official"sv;
        case Action::kPassConfig:
            return "pass-config"sv;
        }
        return "pass-unattributed"sv;
    }
}
