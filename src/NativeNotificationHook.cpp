#include "NativeNotificationHook.h"

#include "Config.h"
#include "ImmersiveIdentity.h"
#include "NotificationContext.h"
#include "TagResolver.h"
#include "TagText.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSE/Translation.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

using namespace std::literals;

namespace VariousNotificationTags::NativeNotificationHook
{
    namespace
    {
#if defined(VXT_DEVELOPMENT_LOGGING) || defined(VNT_COVERAGE_DIAGNOSTICS)
        std::atomic<std::uint64_t> g_messageCounter{ 0 };
#endif
        bool g_installed = false;

        // HUD helper returns through RAX; keep an ABI-sized return type.
        using HUDCallResult = std::uintptr_t;

        [[nodiscard]] std::optional<std::string> ResolveTranslation(std::string_view key)
        {
            std::string translated;
            if (!SKSE::Translation::Translate(std::string(key), translated) || translated.empty()) {
                return std::nullopt;
            }
            return translated;
        }

        [[nodiscard]] bool CategoryEnabled(NotificationContext::Category category)
        {
            if (category == NotificationContext::Category::kSpellMagic) {
                return Config::GetSingleton().SpellMagicTagsEnabled();
            }
            return true;
        }

        struct CreateHUDDataMessageHook
        {
            static HUDCallResult Thunk(RE::HUD_MESSAGE_TYPE type, const char* message)
            {
#if defined(VXT_DEVELOPMENT_LOGGING) || defined(VNT_COVERAGE_DIAGNOSTICS)
                const auto sequence = ++g_messageCounter;
#endif
                const auto* context = NotificationContext::Current();

#ifdef VNT_COVERAGE_DIAGNOSTICS
                SKSE::log::info(
                    "[native:{}] type={} source={} text={}",
                    sequence,
                    static_cast<std::underlying_type_t<RE::HUD_MESSAGE_TYPE>>(type),
                    context ? NotificationContext::CategoryName(context->category) : "none"sv,
                    message ? message : "<null>");
#endif

                if (!message || !context || !CategoryEnabled(context->category)) {
                    return Func(type, message);
                }

                std::optional<std::string> rewritten;
                try {
                    const auto decision = TagResolver::Evaluate(context->attribution);
#ifdef VNT_COVERAGE_DIAGNOSTICS
                    SKSE::log::info(
                        "[present:{}] source={} action={} plugin={} basis={} tag={} text={}",
                        sequence,
                        NotificationContext::CategoryName(context->category),
                        TagResolver::ActionName(decision.action),
                        decision.plugin,
                        decision.basis,
                        decision.tag,
                        message);
#elif defined(VXT_DEVELOPMENT_LOGGING)
                    SKSE::log::debug(
                        "[present:{}] source={} action={} plugin={} basis={} tag={} text={}",
                        sequence,
                        NotificationContext::CategoryName(context->category),
                        TagResolver::ActionName(decision.action),
                        decision.plugin,
                        decision.basis,
                        decision.tag,
                        message);
#endif

                    if (decision.action == TagResolver::Action::kTag && !decision.tag.empty()) {
                        const std::string original(message);
                        const bool translationKey = !original.empty() && original.front() == '$';
                        std::string displayText = original;
                        bool translationReady = true;
                        if (translationKey) {
                            const auto translated = ResolveTranslation(original);
                            if (!translated) {
#ifdef VNT_COVERAGE_DIAGNOSTICS
                                SKSE::log::info("translation-unresolved: key={}", original);
#elif defined(VXT_DEVELOPMENT_LOGGING)
                                SKSE::log::debug("translation-unresolved: key={}", original);
#endif
                                translationReady = false;
                            } else {
                                displayText = *translated;
                            }
                        }

                        if (translationReady) {
                            const auto& config = Config::GetSingleton();
                            const bool immersiveMode = config.ImmersiveMode();
                            const auto tagWrapperStyle = config.TagWrapperStyle();
                            ImmersiveIdentity::SourceMatch immersiveSourceMatch;
                            std::string missingTags;
                            if (immersiveMode) {
                                immersiveSourceMatch = ImmersiveIdentity::MatchSource(
                                    displayText, decision.plugin);
                                if (!immersiveSourceMatch) {
                                    missingTags = ImmersiveIdentity::RenderMissingTags(
                                        displayText,
                                        decision.tag,
                                        decision.plugin,
                                        ImmersiveIdentity::TagMatchMode::kAnyOccurrence,
                                        tagWrapperStyle);
                                }
                            } else {
                                missingTags = ImmersiveIdentity::RenderMissingTags(
                                    displayText,
                                    decision.tag,
                                    decision.plugin,
                                    ImmersiveIdentity::TagMatchMode::kStructured,
                                    tagWrapperStyle);
                            }

                            if (missingTags.empty()) {
#ifdef VNT_COVERAGE_DIAGNOSTICS
                                if (immersiveSourceMatch) {
                                    SKSE::log::info(
                                        "immersive-suppress: source={} reason={} matched={} plugin={} text={}",
                                        NotificationContext::CategoryName(context->category),
                                        ImmersiveIdentity::SourceReasonName(immersiveSourceMatch.reason),
                                        immersiveSourceMatch.matched,
                                        decision.plugin,
                                        displayText);
                                } else {
                                    SKSE::log::info(
                                        "redundant: source={} tag={} text={}",
                                        NotificationContext::CategoryName(context->category),
                                        decision.tag,
                                        displayText);
                                }
#elif defined(VXT_DEVELOPMENT_LOGGING)
                                if (immersiveSourceMatch) {
                                    SKSE::log::debug(
                                        "immersive-suppress: source={} reason={} matched={} plugin={} text={}",
                                        NotificationContext::CategoryName(context->category),
                                        ImmersiveIdentity::SourceReasonName(immersiveSourceMatch.reason),
                                        immersiveSourceMatch.matched,
                                        decision.plugin,
                                        displayText);
                                } else {
                                    SKSE::log::debug(
                                        "redundant: source={} tag={} text={}",
                                        NotificationContext::CategoryName(context->category),
                                        decision.tag,
                                        displayText);
                                }
#endif
                            } else {
                                rewritten = VariousTagText::PlaceRenderedTags(
                                    displayText,
                                    missingTags,
                                    config.TagPosition());
#ifdef VNT_COVERAGE_DIAGNOSTICS
                                SKSE::log::info(
                                    "dispatch: source={} translated={} text={}",
                                    NotificationContext::CategoryName(context->category),
                                    translationKey,
                                    *rewritten);
#elif defined(VXT_DEVELOPMENT_LOGGING)
                                SKSE::log::debug(
                                    "dispatch: source={} translated={} text={}",
                                    NotificationContext::CategoryName(context->category),
                                    translationKey,
                                    *rewritten);
#endif
                            }
                        }
                    }
                } catch (const std::exception& exception) {
                    SKSE::log::error(
                        "Notification tagging failed; original notification shown: {}",
                        exception.what());
                } catch (...) {
                    SKSE::log::error(
                        "Notification tagging failed; original notification shown: unknown exception");
                }

                // Func() copies the string into HUDData.
                return Func(type, rewritten ? rewritten->c_str() : message);
            }

            inline static REL::Relocation<decltype(Thunk)> Func;
        };
    }

    bool Install()
    {
        if (g_installed) {
            return true;
        }

        std::uintptr_t base;
        std::uintptr_t offset;
        if (REL::Module::IsVR()) {
            base = REL::RelocationID(52050, 52933).address();
            offset = 0x19Bu;
        } else {
            base = REL::RelocationID(52050, 52933, 0).address();
            offset = REL::Module::IsAE() ? 0x31Du : 0x19Bu;
        }
        if (!base) {
            SKSE::log::error("Native hook relocation failed");
            return false;
        }

        const auto target = base + offset;
        const auto opcode = *reinterpret_cast<const std::uint8_t*>(target);
        if (opcode != 0xE8u) {
            SKSE::log::error(
                "Native hook opcode mismatch at 0x{:X}: 0x{:02X}",
                target,
                opcode);
            return false;
        }

        auto& trampoline = SKSE::GetTrampoline();
        CreateHUDDataMessageHook::Func = trampoline.write_call<5>(
            target, CreateHUDDataMessageHook::Thunk);

        g_installed = true;
        SKSE::log::debug("Native hook installed: 0x{:X}", target);
        return true;
    }
}
