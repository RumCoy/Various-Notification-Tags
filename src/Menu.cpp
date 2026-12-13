#include "Menu.h"

#include "Config.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSEMenuFramework.h>

#include <array>
#include <cstddef>

namespace VariousNotificationTags::Menu
{
    namespace
    {
        constexpr std::array<VariousTagText::Style, 3> kWrapperStyles{
            VariousTagText::Style::kBraces,
            VariousTagText::Style::kParentheses,
            VariousTagText::Style::kBrackets
        };
        constexpr std::array<VariousTagText::Position, 2> kTagPositions{
            VariousTagText::Position::kEnd,
            VariousTagText::Position::kStart
        };

        [[nodiscard]] int WrapperStyleIndex(VariousTagText::Style style) noexcept
        {
            for (std::size_t index = 0; index < kWrapperStyles.size(); ++index) {
                if (kWrapperStyles[index] == style) return static_cast<int>(index);
            }
            return 0;
        }

        [[nodiscard]] int TagPositionIndex(VariousTagText::Position position) noexcept
        {
            return position == VariousTagText::Position::kEnd ? 0 : 1;
        }

        void __stdcall RenderSettings()
        {
            auto& config = Config::GetSingleton();

            bool enabled = config.Enabled();
            if (ImGuiMCP::Checkbox("Enable Various Notification Tags", &enabled)) {
                (void)config.SetEnabledFromMenu(enabled);
            }

            bool spellMagicTagsEnabled = config.SpellMagicTagsEnabled();
            if (ImGuiMCP::Checkbox(
                    "Enable spell & magic notifications", &spellMagicTagsEnabled)) {
                (void)config.SetSpellMagicTagsEnabledFromMenu(spellMagicTagsEnabled);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: ON\n"
                    "> Tags for spell and magic-related notifications");
            }

            bool immersiveMode = config.ImmersiveMode();
            if (ImGuiMCP::Checkbox(
                    "Enable \"immersive\" mode (more aggressive auto-hide feature)",
                    &immersiveMode)) {
                (void)config.SetImmersiveModeFromMenu(immersiveMode);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: ON\n"
                    "> Hides plugin tags when the notification already identifies the source");
            }

            bool pluginNameFallbackEnabled = config.PluginNameFallbackEnabled();
            if (ImGuiMCP::Checkbox(
                    "Allow plugin-filename fallback tags", &pluginNameFallbackEnabled)) {
                (void)config.SetPluginNameFallbackEnabledFromMenu(pluginNameFallbackEnabled);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: ON\n"
                    "> Uses plugin filename as tag for unconfigured plugins");
            }

            bool officialContentTagsEnabled = config.OfficialContentTagsEnabled();
            if (ImGuiMCP::Checkbox(
                    "Allow tags for Official (vanilla/CC) content",
                    &officialContentTagsEnabled)) {
                (void)config.SetOfficialContentTagsEnabledFromMenu(officialContentTagsEnabled);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: OFF\n"
                    "> Allows tags such as (Fishing) or (Skyrim)");
            }

            int wrapperStyle = WrapperStyleIndex(config.TagWrapperStyle());
            const char* wrapperStyleNames[] = {
                "Braces { }",
                "Parentheses ( )",
                "Brackets [ ]"
            };
            if (ImGuiMCP::Combo(
                    "Tag wrapper", &wrapperStyle, wrapperStyleNames,
                    static_cast<int>(kWrapperStyles.size()))) {
                (void)config.SetTagWrapperStyleFromMenu(
                    kWrapperStyles[static_cast<std::size_t>(wrapperStyle)]);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: BRACES");
            }

            int tagPosition = TagPositionIndex(config.TagPosition());
            const char* tagPositionNames[] = { "End", "Start" };
            if (ImGuiMCP::Combo(
                    "Tag position", &tagPosition, tagPositionNames,
                    static_cast<int>(kTagPositions.size()))) {
                (void)config.SetTagPositionFromMenu(
                    kTagPositions[static_cast<std::size_t>(tagPosition)]);
            }
            if (ImGuiMCP::IsItemHovered(0)) {
                ImGuiMCP::SetTooltip(
                    "DEFAULT: END\n"
                    "> Positions/places tags before or after text");
            }
        }

        [[nodiscard]] bool IsAvailable()
        {
            return SKSEMenuFramework::IsInstalled() &&
                   SKSEMenuFramework::GetMenuFrameworkVersion() > 0.0F;
        }
    }

    void Register()
    {
        static bool registered = false;
        if (registered) return;
        if (!IsAvailable()) {
            SKSE::log::info("SKSE Menu Framework not detected; in-game settings menu unavailable");
            return;
        }

        SKSE::log::info(
            "SKSE Menu Framework: {}",
            SKSEMenuFramework::GetMenuFrameworkVersion());
        SKSEMenuFramework::SetSection("Various x Tags");
        SKSEMenuFramework::AddSectionItem("Notifications", RenderSettings);
        registered = true;
    }
}
