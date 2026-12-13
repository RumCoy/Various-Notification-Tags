#include "Config.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <cctype>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace
{
    [[nodiscard]] std::string Lower(std::string value)
    {
        std::transform(value.begin(), value.end(), value.begin(),
            [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return value;
    }
}

namespace VariousNotificationTags
{
    bool Rule::Allows(std::uint32_t localFormID, bool lightFormID) const
    {
        const auto mask = lightFormID ? 0x00000FFFu : 0x00FFFFFFu;
        const auto matches = [localFormID, mask](const auto& forms) {
            if (forms.contains(localFormID)) return true;
            for (const auto configuredFormID : forms) {
                if ((configuredFormID & mask) == localFormID) return true;
            }
            return false;
        };
        if (matches(excludeForms)) return false;
        return includeForms.empty() || matches(includeForms);
    }

    Config& Config::GetSingleton()
    {
        static Config instance;
        return instance;
    }

    void Config::Reset()
    {
        enabled_.store(true, std::memory_order_relaxed);
        pluginNameFallbackEnabled_.store(true, std::memory_order_relaxed);
        immersiveMode_.store(true, std::memory_order_relaxed);
        spellMagicTagsEnabled_.store(true, std::memory_order_relaxed);
        officialContentTagsEnabled_.store(false, std::memory_order_relaxed);
        tagWrapperStyle_.store(VariousTagText::Style::kBraces, std::memory_order_relaxed);
        tagPosition_.store(VariousTagText::Position::kEnd, std::memory_order_relaxed);

        userEnabledOverride_.reset();
        userPluginNameFallbackEnabledOverride_.reset();
        userImmersiveModeOverride_.reset();
        userSpellMagicTagsEnabledOverride_.reset();
        userOfficialContentTagsEnabledOverride_.reset();
        userTagWrapperStyleOverride_.reset();
        userTagPositionOverride_.reset();

        cachedEnabledOverride_.reset();
        cachedPluginNameFallbackEnabledOverride_.reset();
        cachedImmersiveModeOverride_.reset();
        cachedSpellMagicTagsEnabledOverride_.reset();
        cachedOfficialContentTagsEnabledOverride_.reset();
        cachedTagWrapperStyleOverride_.reset();
        cachedTagPositionOverride_.reset();

        tagDeck_.plugins.clear();
        officialPlugins_.clear();
        rules_.clear();
    }

    bool Config::Load(std::string_view embeddedTagDeck,
        std::string_view embeddedOfficialTagDeck,
        const std::filesystem::path& userConfigPath,
        const std::filesystem::path& tempCachePath,
        bool isExternal)
    {
        Reset();
        userConfigPath_ = userConfigPath;
        tempCachePath_ = tempCachePath;
        if (!LoadTagDeck(embeddedTagDeck, isExternal)) return false;
        if (!LoadOfficialTagDeck(embeddedOfficialTagDeck, isExternal)) return false;
        const auto dynamicCount = LoadTagDeckDynamicFiles(userConfigPath_.parent_path());
        ResolveTagDeck();

        const bool loadedTempCache = LoadTempCache(tempCachePath_);
        const bool loadedUser = LoadTomlUserFile(userConfigPath_);
        if (loadedUser && !SyncUserGeneralSettingsToTempCache()) {
            SKSE::log::debug("Temp cache sync failed: {}", tempCachePath_.string());
        }

        SKSE::log::debug(
            "Config: rules={} enabled={} fallback={} immersive={} spellMagic={} official={} wrapper={} position={} user={} tempCache={} tagDeckOverlays={}",
            rules_.size(), Enabled(), PluginNameFallbackEnabled(), ImmersiveMode(), SpellMagicTagsEnabled(),
            OfficialContentTagsEnabled(), VariousTagText::StyleName(TagWrapperStyle()),
            VariousTagText::PositionName(TagPosition()), loadedUser, loadedTempCache, dynamicCount);
        return true;
    }

    bool Config::LoadOfficialTagDeck(std::string_view source, bool isExternal)
    {
        try {
            auto parsed = VxTTagDeck::Parse(source, VxTTagDeck::ParseMode::kCanonical);
            officialPlugins_.reserve(parsed.deck.plugins.size());
            for (auto& [pluginName, entry] : parsed.deck.plugins) {
                officialPlugins_.insert(pluginName);
                tagDeck_.plugins.insert_or_assign(pluginName, std::move(entry));
            }
            SKSE::log::info("Official Tag Deck: plugins={}", officialPlugins_.size());
            return true;
        } catch (const std::exception& error) {
            if (isExternal) {
                SKSE::log::warn("External Official Tag Deck load failed: {}", error.what());
            } else {
                SKSE::log::critical("Embedded Official Tag Deck load failed: {}", error.what());
            }
            return false;
        }
    }

    bool Config::Enabled() const noexcept { return enabled_.load(std::memory_order_relaxed); }
    bool Config::PluginNameFallbackEnabled() const noexcept { return pluginNameFallbackEnabled_.load(std::memory_order_relaxed); }
    bool Config::ImmersiveMode() const noexcept { return immersiveMode_.load(std::memory_order_relaxed); }
    bool Config::SpellMagicTagsEnabled() const noexcept { return spellMagicTagsEnabled_.load(std::memory_order_relaxed); }
    bool Config::OfficialContentTagsEnabled() const noexcept { return officialContentTagsEnabled_.load(std::memory_order_relaxed); }
    VariousTagText::Style Config::TagWrapperStyle() const noexcept { return tagWrapperStyle_.load(std::memory_order_relaxed); }
    VariousTagText::Position Config::TagPosition() const noexcept { return tagPosition_.load(std::memory_order_relaxed); }

    bool Config::SetEnabledFromMenu(bool value)
    {
        enabled_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .enabled = value });
    }
    bool Config::SetPluginNameFallbackEnabledFromMenu(bool value)
    {
        pluginNameFallbackEnabled_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .pluginNameFallbackEnabled = value });
    }
    bool Config::SetImmersiveModeFromMenu(bool value)
    {
        immersiveMode_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .immersiveMode = value });
    }
    bool Config::SetSpellMagicTagsEnabledFromMenu(bool value)
    {
        spellMagicTagsEnabled_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .spellMagicTagsEnabled = value });
    }
    bool Config::SetOfficialContentTagsEnabledFromMenu(bool value)
    {
        officialContentTagsEnabled_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .officialContentTagsEnabled = value });
    }
    bool Config::SetTagWrapperStyleFromMenu(VariousTagText::Style value)
    {
        tagWrapperStyle_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .tagWrapperStyle = value });
    }
    bool Config::SetTagPositionFromMenu(VariousTagText::Position value)
    {
        tagPosition_.store(value, std::memory_order_relaxed);
        return PersistMenuSettings(MenuSettingsUpdate{ .tagPosition = value });
    }

    bool Config::PersistMenuSettings(const MenuSettingsUpdate& update)
    {
        bool cacheChanged = false;
        const auto cacheBool = [&cacheChanged](const std::optional<bool>& source, std::optional<bool>& destination) {
            if (!source) return;
            destination = source;
            cacheChanged = true;
        };
        cacheBool(update.enabled, cachedEnabledOverride_);
        cacheBool(update.pluginNameFallbackEnabled, cachedPluginNameFallbackEnabledOverride_);
        cacheBool(update.immersiveMode, cachedImmersiveModeOverride_);
        cacheBool(update.spellMagicTagsEnabled, cachedSpellMagicTagsEnabledOverride_);
        cacheBool(update.officialContentTagsEnabled, cachedOfficialContentTagsEnabledOverride_);
        if (update.tagWrapperStyle) {
            cachedTagWrapperStyleOverride_ = update.tagWrapperStyle;
            cacheChanged = true;
        }
        if (update.tagPosition) {
            cachedTagPositionOverride_ = update.tagPosition;
            cacheChanged = true;
        }

        bool saved = true;
        if (cacheChanged && !WriteTempCache()) {
            SKSE::log::error("Menu settings cache could not be saved: {}", tempCachePath_.string());
            saved = false;
        }
        if (!UpdateUserConfig(update)) saved = false;
        return saved;
    }

    bool Config::SyncUserGeneralSettingsToTempCache()
    {
        bool changed = false;
        const auto syncBool = [&changed](const std::optional<bool>& source, std::optional<bool>& destination) {
            if (!source || destination == source) return;
            destination = source;
            changed = true;
        };
        syncBool(userEnabledOverride_, cachedEnabledOverride_);
        syncBool(userPluginNameFallbackEnabledOverride_, cachedPluginNameFallbackEnabledOverride_);
        syncBool(userImmersiveModeOverride_, cachedImmersiveModeOverride_);
        syncBool(userSpellMagicTagsEnabledOverride_, cachedSpellMagicTagsEnabledOverride_);
        syncBool(userOfficialContentTagsEnabledOverride_, cachedOfficialContentTagsEnabledOverride_);
        if (userTagWrapperStyleOverride_ && cachedTagWrapperStyleOverride_ != userTagWrapperStyleOverride_) {
            cachedTagWrapperStyleOverride_ = userTagWrapperStyleOverride_;
            changed = true;
        }
        if (userTagPositionOverride_ && cachedTagPositionOverride_ != userTagPositionOverride_) {
            cachedTagPositionOverride_ = userTagPositionOverride_;
            changed = true;
        }
        return !changed || WriteTempCache();
    }

    bool Config::IsOfficialPlugin(std::string_view pluginName) const
    {
        return officialPlugins_.contains(Lower(std::string(pluginName)));
    }

    const Rule* Config::FindRule(std::string_view pluginName) const
    {
        const auto found = rules_.find(Lower(std::string(pluginName)));
        return found == rules_.end() ? nullptr : std::addressof(found->second);
    }

    std::size_t Config::RuleCount() const noexcept { return rules_.size(); }
    const VxTTagDeck::Deck& Config::MergedTagDeck() const noexcept { return tagDeck_; }
}
