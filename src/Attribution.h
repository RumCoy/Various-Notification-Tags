#pragma once

#include "FormOrigin.h"

#include <RE/Skyrim.h>

#include <cstddef>
#include <optional>
#include <string_view>

namespace VariousNotificationTags::Attribution
{
    enum class Status
    {
        kAttributed,
        kAmbiguous,
        kUnresolved
    };

    struct Decision
    {
        Status status{ Status::kUnresolved };
        std::optional<std::size_t> frameDepth;
        std::optional<FormOrigin::Provenance> provenance;
    };

    [[nodiscard]] Decision Resolve(
        const RE::BSTSmartPointer<RE::BSScript::Stack>& stack,
        RE::BSScript::Internal::VirtualMachine* vm);

    [[nodiscard]] Decision ResolveFromFrame(
        const RE::BSScript::StackFrame* frame,
        RE::BSScript::Internal::VirtualMachine* vm);

    [[nodiscard]] Decision ResolveForm(const RE::TESForm* form);

    [[nodiscard]] std::string_view StatusName(Status status);

    void Log(const Decision& decision);
}
