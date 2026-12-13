#include "Attribution.h"

#include <SKSE/SKSE.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#ifdef GetObject
#	undef GetObject
#endif

using namespace std::literals;

namespace VariousNotificationTags::Attribution
{
    namespace
    {
        constexpr std::size_t kMaxFrames = 16;
        constexpr std::size_t kMaxHandleParents = 8;

        struct FormHandleKind
        {
            RE::FormType type;
        };

        constexpr std::array<FormHandleKind, 4> kDirectFormKinds{
            FormHandleKind{ RE::FormType::Quest },
            FormHandleKind{ RE::FormType::ActorCharacter },
            FormHandleKind{ RE::FormType::Reference },
            FormHandleKind{ RE::FormType::Info }
        };

        struct Candidate
        {
            int strength{};
            FormOrigin::Provenance provenance;
        };

        [[nodiscard]] bool SameAttribution(
            const FormOrigin::Provenance& lhs,
            const FormOrigin::Provenance& rhs)
        {
            return lhs.origin.filename == rhs.origin.filename &&
                   lhs.winner.filename == rhs.winner.filename;
        }

        void AddCandidate(
            std::vector<Candidate>& candidates,
            int strength,
            const RE::TESForm* form)
        {
            if (const auto provenance = FormOrigin::Resolve(form)) {
                candidates.push_back(Candidate{
                    .strength = strength,
                    .provenance = *provenance
                });
            }
        }

        void CollectHandleCandidates(
            std::vector<Candidate>& candidates,
            RE::BSScript::IObjectHandlePolicy* policy,
            std::uint64_t handle,
            int strength)
        {
            if (!policy || handle == policy->EmptyHandle() ||
                !policy->IsHandleObjectAvailable(handle)) {
                return;
            }

            for (const auto& kind : kDirectFormKinds) {
                if (policy->HandleIsType(kind.type, handle)) {
                    AddCandidate(
                        candidates,
                        strength,
                        policy->GetObjectForHandle(kind.type, handle));
                }
            }

            if (policy->HandleIsType(RE::BGSRefAlias::VMTYPEID, handle)) {
                const auto* alias = static_cast<RE::BGSRefAlias*>(
                    policy->GetObjectForHandle(RE::BGSRefAlias::VMTYPEID, handle));
                if (alias) {
                    AddCandidate(candidates, strength, alias->owningQuest);
                }
            }

            if (policy->HandleIsType(RE::BGSLocAlias::VMTYPEID, handle)) {
                const auto* alias = static_cast<RE::BGSLocAlias*>(
                    policy->GetObjectForHandle(RE::BGSLocAlias::VMTYPEID, handle));
                if (alias) {
                    AddCandidate(candidates, strength, alias->owningQuest);
                }
            }

            if (policy->HandleIsType(RE::ActiveEffect::VMTYPEID, handle)) {
                const auto* activeEffect = static_cast<RE::ActiveEffect*>(
                    policy->GetObjectForHandle(RE::ActiveEffect::VMTYPEID, handle));
                if (activeEffect) {
                    AddCandidate(candidates, strength, activeEffect->GetBaseObject());
                    AddCandidate(candidates, strength, activeEffect->spell);
                    AddCandidate(candidates, strength, activeEffect->source);
                }
            }
        }

        void CollectFrameCandidates(
            std::vector<Candidate>& candidates,
            const RE::BSScript::StackFrame* frame,
            RE::BSScript::IObjectHandlePolicy* policy)
        {
            if (!frame || !policy || !frame->self.IsObject() || frame->self.IsNoneObject()) {
                return;
            }

            const auto object = frame->self.GetObject();
            if (!object) {
                return;
            }

            const auto handle = object->GetHandle();
            if (handle == policy->EmptyHandle() || !policy->IsHandleObjectAvailable(handle)) {
                return;
            }

            CollectHandleCandidates(candidates, policy, handle, 300);

            auto current = handle;
            for (std::size_t depth = 0;
                 depth < kMaxHandleParents && policy->HasParent(current);
                 ++depth) {
                const auto parent = policy->GetParentHandle(current);
                if (parent == current || parent == policy->EmptyHandle()) {
                    break;
                }

                if (policy->IsHandleObjectAvailable(parent)) {
                    CollectHandleCandidates(
                        candidates,
                        policy,
                        parent,
                        100 - static_cast<int>(depth));
                }
                current = parent;
            }
        }

        [[nodiscard]] Decision SelectFrame(
            const std::vector<Candidate>& candidates,
            std::size_t frameDepth)
        {
            Decision decision;
            if (candidates.empty()) {
                return decision;
            }

            const auto strongest = std::max_element(
                candidates.begin(), candidates.end(),
                [](const Candidate& left, const Candidate& right) {
                    return left.strength < right.strength;
                })->strength;

            const FormOrigin::Provenance* selected = nullptr;
            bool ambiguous = false;
            for (const auto& candidate : candidates) {
                if (candidate.strength != strongest) {
                    continue;
                }

                if (!selected) {
                    selected = std::addressof(candidate.provenance);
                    continue;
                }
                if (!SameAttribution(*selected, candidate.provenance)) {
                    ambiguous = true;
                    break;
                }
            }

            decision.frameDepth = frameDepth;
            if (!selected) {
                return decision;
            }
            if (ambiguous) {
                decision.status = Status::kAmbiguous;
                return decision;
            }

            decision.status = Status::kAttributed;
            decision.provenance = *selected;
            return decision;
        }
    }

    Decision Resolve(
        const RE::BSTSmartPointer<RE::BSScript::Stack>& stack,
        RE::BSScript::Internal::VirtualMachine* vm)
    {
        if (!stack) {
            return {};
        }
        return ResolveFromFrame(stack->top, vm);
    }

    Decision ResolveFromFrame(
        const RE::BSScript::StackFrame* frame,
        RE::BSScript::Internal::VirtualMachine* vm)
    {
        if (!frame || !vm) {
            return {};
        }

        auto* policy = vm->GetObjectHandlePolicy1();
        if (!policy) {
            return {};
        }

        std::size_t frameDepth = 0;
        for (auto* current = frame;
             current && frameDepth < kMaxFrames;
             current = current->previousFrame, ++frameDepth) {
            std::vector<Candidate> candidates;
            CollectFrameCandidates(candidates, current, policy);
            if (!candidates.empty()) {
                return SelectFrame(candidates, frameDepth);
            }
        }

        return {};
    }

    Decision ResolveForm(const RE::TESForm* form)
    {
        Decision decision;
        if (const auto provenance = FormOrigin::Resolve(form)) {
            decision.status = Status::kAttributed;
            decision.provenance = *provenance;
        }
        return decision;
    }

    std::string_view StatusName(Status status)
    {
        switch (status) {
        case Status::kAttributed:
            return "attributed"sv;
        case Status::kAmbiguous:
            return "ambiguous"sv;
        case Status::kUnresolved:
            return "unresolved"sv;
        }
        return "unresolved"sv;
    }

    void Log(const Decision& decision)
    {
        if (decision.provenance) {
            SKSE::log::info(
                "attribution: status={} frame={} origin={} winner={}",
                StatusName(decision.status),
                decision.frameDepth.value_or(0),
                decision.provenance->origin.filename,
                decision.provenance->winner.filename);
            return;
        }

        SKSE::log::info(
            "attribution: status={} frame={}",
            StatusName(decision.status),
            decision.frameDepth.value_or(0));
    }
}
