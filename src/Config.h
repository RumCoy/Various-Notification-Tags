#pragma once

#include "TagDeck.h"
#include "TagText.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace VariousNotificationTags
{
    struct MenuSettingsUpdate
    {
        std::optional<bool> enabled;
        std::optional<bool> pluginNameFallbackEnabled;
        std::optional<bool> immersiveMode;
        std::optional<bool> spellMagicTagsEnabled;
        std::optional<bool> officialContentTagsEnabled;
        std::optional<VariousTagText::Style> tagWrapperStyle;
        std::optional<VariousTagText::Position> tagPosition;
    };

    struct Rule
    {
        bool requiresPluginNameFallback{ false };
        std::string tag;
        std::unordered_set<std::uint32_t> includeForms;
        std::unordered_set<std::uint32_t> excludeForms;
        bool tagEnabled{ true };

        [[nodiscard]] bool Allows(std::uint32_t localFormID, bool lightFormID) const;
    };

    class Config
    {
    public:
        static Config& GetSingleton();

        bool Load(std::string_view embeddedTagDeck,
            std::string_view embeddedOfficialTagDeck,
            const std::filesystem::path& userConfigPath,
            const std::filesystem::path& tempCachePath,
            bool isExternal = false);

        [[nodiscard]] bool Enabled() const noexcept;
        [[nodiscard]] bool SetEnabledFromMenu(bool enabled);
        [[nodiscard]] bool PluginNameFallbackEnabled() const noexcept;
        [[nodiscard]] bool SetPluginNameFallbackEnabledFromMenu(bool enabled);
        [[nodiscard]] bool ImmersiveMode() const noexcept;
        [[nodiscard]] bool SetImmersiveModeFromMenu(bool enabled);
        [[nodiscard]] bool SpellMagicTagsEnabled() const noexcept;
        [[nodiscard]] bool SetSpellMagicTagsEnabledFromMenu(bool enabled);
        [[nodiscard]] bool OfficialContentTagsEnabled() const noexcept;
        [[nodiscard]] bool SetOfficialContentTagsEnabledFromMenu(bool enabled);
        [[nodiscard]] VariousTagText::Style TagWrapperStyle() const noexcept;
        [[nodiscard]] bool SetTagWrapperStyleFromMenu(VariousTagText::Style style);
        [[nodiscard]] VariousTagText::Position TagPosition() const noexcept;
        [[nodiscard]] bool SetTagPositionFromMenu(VariousTagText::Position position);
        [[nodiscard]] bool IsOfficialPlugin(std::string_view pluginName) const;
        [[nodiscard]] const Rule* FindRule(std::string_view pluginName) const;
        [[nodiscard]] std::size_t RuleCount() const noexcept;
        [[nodiscard]] const VxTTagDeck::Deck& MergedTagDeck() const noexcept;

    private:
        void Reset();
        bool LoadTagDeck(std::string_view source, bool isExternal);
        bool LoadOfficialTagDeck(std::string_view source, bool isExternal);
        std::size_t LoadTagDeckDynamicFiles(const std::filesystem::path& directory);
        void ResolveTagDeck();
        bool LoadTempCache(const std::filesystem::path& path);
        bool LoadTomlUserFile(const std::filesystem::path& path);
        bool LoadToml(std::string_view source, std::string sourceName);

        [[nodiscard]] bool PersistMenuSettings(const MenuSettingsUpdate& update);
        [[nodiscard]] bool SyncUserGeneralSettingsToTempCache();
        [[nodiscard]] bool WriteTempCache() const;
        [[nodiscard]] bool UpdateUserConfig(const MenuSettingsUpdate& update) const;

        std::atomic_bool enabled_{ true };
        std::atomic_bool pluginNameFallbackEnabled_{ true };
        std::atomic_bool immersiveMode_{ true };
        std::atomic_bool spellMagicTagsEnabled_{ true };
        std::atomic_bool officialContentTagsEnabled_{ false };
        std::atomic<VariousTagText::Style> tagWrapperStyle_{ VariousTagText::Style::kBraces };
        std::atomic<VariousTagText::Position> tagPosition_{ VariousTagText::Position::kEnd };

        std::optional<bool> userEnabledOverride_;
        std::optional<bool> userPluginNameFallbackEnabledOverride_;
        std::optional<bool> userImmersiveModeOverride_;
        std::optional<bool> userSpellMagicTagsEnabledOverride_;
        std::optional<bool> userOfficialContentTagsEnabledOverride_;
        std::optional<VariousTagText::Style> userTagWrapperStyleOverride_;
        std::optional<VariousTagText::Position> userTagPositionOverride_;

        std::optional<bool> cachedEnabledOverride_;
        std::optional<bool> cachedPluginNameFallbackEnabledOverride_;
        std::optional<bool> cachedImmersiveModeOverride_;
        std::optional<bool> cachedSpellMagicTagsEnabledOverride_;
        std::optional<bool> cachedOfficialContentTagsEnabledOverride_;
        std::optional<VariousTagText::Style> cachedTagWrapperStyleOverride_;
        std::optional<VariousTagText::Position> cachedTagPositionOverride_;

        std::filesystem::path userConfigPath_;
        std::filesystem::path tempCachePath_;
        VxTTagDeck::Deck tagDeck_;
        std::unordered_set<std::string> officialPlugins_;
        std::unordered_map<std::string, Rule> rules_;
    };
}
