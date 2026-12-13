#include "MagicNotificationSources.h"

#include "Attribution.h"
#include "NotificationContext.h"

#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <cstdint>
#include <string_view>
#include <type_traits>

using namespace std::literals;

namespace VariousNotificationTags::MagicNotificationSources
{
    namespace
    {
        using FailureFeedbackFunction = void (*)(
            RE::ActorMagicCaster*,
            RE::MagicSystem::CannotCastReason);

        void Forward(
            RE::ActorMagicCaster* caster,
            RE::MagicSystem::CannotCastReason reason,
            const REL::Relocation<FailureFeedbackFunction>& original,
            std::string_view site [[maybe_unused]]);

        struct FailureFeedbackSiteOne
        {
            static void Thunk(
                RE::ActorMagicCaster* caster,
                RE::MagicSystem::CannotCastReason reason)
            {
                Forward(caster, reason, Func, "cast-failure-1"sv);
            }

            inline static REL::Relocation<FailureFeedbackFunction> Func;
        };

        struct FailureFeedbackSiteTwo
        {
            static void Thunk(
                RE::ActorMagicCaster* caster,
                RE::MagicSystem::CannotCastReason reason)
            {
                Forward(caster, reason, Func, "cast-failure-2"sv);
            }

            inline static REL::Relocation<FailureFeedbackFunction> Func;
        };

        bool g_installed = false;

        void Forward(
            RE::ActorMagicCaster* caster,
            RE::MagicSystem::CannotCastReason reason,
            const REL::Relocation<FailureFeedbackFunction>& original,
            std::string_view site [[maybe_unused]])
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* spell = caster ? caster->currentSpell : nullptr;
            if (!caster || !player || caster->actor != player || !spell) {
                original(caster, reason);
                return;
            }

            const auto attribution = Attribution::ResolveForm(spell);
#ifdef VNT_COVERAGE_DIAGNOSTICS
            SKSE::log::info(
                "[source] cast-failure site={} spell=0x{:08X} reason={}",
                site,
                spell->GetFormID(),
                static_cast<std::underlying_type_t<RE::MagicSystem::CannotCastReason>>(reason));
            Attribution::Log(attribution);
#endif

            NotificationContext::Scope scope({
                NotificationContext::Category::kSpellMagic,
                attribution
            });
            original(caster, reason);
        }

        [[nodiscard]] bool IsCallInstruction(std::uintptr_t target, std::string_view label)
        {
            const auto opcode = *reinterpret_cast<const std::uint8_t*>(target);
            if (opcode == 0xE8u) {
                return true;
            }

            SKSE::log::warn(
                "Magic cast-failure tagging unavailable: {} opcode mismatch at 0x{:X}: 0x{:02X}",
                label,
                target,
                opcode);
            return false;
        }
    }

    bool Install()
    {
        if (g_installed) {
            return true;
        }

        if (REL::Module::IsVR()) {
            SKSE::log::info("Magic cast-failure tagging unavailable on Skyrim VR");
            return false;
        }

        const auto siteOneBase = REL::RelocationID(33355, 34136, 0).address();
        const auto siteTwoBase = REL::RelocationID(33358, 34139, 0).address();
        if (!siteOneBase || !siteTwoBase) {
            SKSE::log::warn("Magic cast-failure tagging unavailable: relocation failed");
            return false;
        }

        const auto siteOne = siteOneBase + 0x51u;
        const auto siteTwo = siteTwoBase + 0xB9u;
        if (!IsCallInstruction(siteOne, "cast-failure-1"sv) ||
            !IsCallInstruction(siteTwo, "cast-failure-2"sv)) {
            return false;
        }

        auto& trampoline = SKSE::GetTrampoline();
        FailureFeedbackSiteOne::Func = trampoline.write_call<5>(
            siteOne, FailureFeedbackSiteOne::Thunk);
        FailureFeedbackSiteTwo::Func = trampoline.write_call<5>(
            siteTwo, FailureFeedbackSiteTwo::Thunk);

        g_installed = true;
        SKSE::log::debug("Magic hooks installed: 0x{:X}, 0x{:X}", siteOne, siteTwo);
        return true;
    }
}
