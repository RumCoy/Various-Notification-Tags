#include "PapyrusNotificationSources.h"

#include "Attribution.h"
#include "NotificationContext.h"

#include <RE/P/PackUnpack.h>
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#ifdef GetObject
#	undef GetObject
#endif

using namespace std::literals;

namespace VariousNotificationTags::PapyrusNotificationSources
{
    namespace
    {
        using VM = RE::BSScript::Internal::VirtualMachine;
        using Function = RE::BSScript::IFunction;
        using NativeFunctionBase = RE::BSScript::NF_util::NativeFunctionBase;
        using Stack = RE::BSScript::Stack;
        using CallResult = RE::BSScript::IFunction::CallResult;
        using CallFunction = CallResult (*)(
            NativeFunctionBase*,
            const RE::BSTSmartPointer<Stack>&,
            RE::BSScript::ErrorLogger*,
            VM*,
            bool);

        constexpr std::size_t kCallSlot = 0x0F;
        constexpr std::size_t kNativeFunctionVTableEntries = 0x17;

        struct HookState
        {
            std::array<std::uintptr_t, kNativeFunctionVTableEntries + 1> vtable{};
            CallFunction original{};
            Function* function{};
        };

        HookState g_debugNotification;
        HookState g_actorAddSpell;
        HookState g_messageShow;
        HookState g_objectReferenceAddToMap;
        bool g_installed = false;

        [[nodiscard]] bool IsFunction(
            const Function* function,
            std::string_view objectType,
            std::string_view name)
        {
            return function && function->GetIsNative() &&
                   std::string_view(function->GetObjectTypeName().c_str()) == objectType &&
                   std::string_view(function->GetName().c_str()) == name;
        }

        [[nodiscard]] RE::BSScript::ObjectTypeInfo* FindType(VM* vm, std::string_view name)
        {
            if (!vm) {
                return nullptr;
            }

            RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> typeInfo;
            const RE::BSFixedString typeName{ name };
            if (!vm->GetScriptObjectTypeNoLoad1(typeName, typeInfo) || !typeInfo) {
                if (!vm->GetScriptObjectType1(typeName, typeInfo) || !typeInfo) {
                    return nullptr;
                }
            }
            return typeInfo.get();
        }

        [[nodiscard]] Function* FindGlobalFunction(
            VM* vm, std::string_view objectType, std::string_view name)
        {
            auto* typeInfo = FindType(vm, objectType);
            if (!typeInfo) {
                return nullptr;
            }
            auto* functions = typeInfo->GetGlobalFuncIter();
            const auto count = typeInfo->GetNumGlobalFuncs();
            if (!functions) {
                return nullptr;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                if (auto* function = functions[index].func.get();
                    IsFunction(function, objectType, name)) {
                    return function;
                }
            }
            return nullptr;
        }

        [[nodiscard]] Function* FindMemberFunction(
            VM* vm, std::string_view objectType, std::string_view name)
        {
            auto* typeInfo = FindType(vm, objectType);
            if (!typeInfo) {
                return nullptr;
            }
            auto* functions = typeInfo->GetMemberFuncIter();
            const auto count = typeInfo->GetNumMemberFuncs();
            if (!functions) {
                return nullptr;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                if (auto* function = functions[index].func.get();
                    IsFunction(function, objectType, name)) {
                    return function;
                }
            }
            return nullptr;
        }

        [[nodiscard]] RE::BSScript::StackFrame* FindFrame(
            const RE::BSTSmartPointer<Stack>& stack, const Function* function)
        {
            if (!stack || !function) {
                return nullptr;
            }
            for (auto* frame = stack->top; frame; frame = frame->previousFrame) {
                if (frame->owningFunction.get() == function) {
                    return frame;
                }
            }
            return nullptr;
        }

        [[nodiscard]] RE::BSScript::Variable* FrameVariable(
            RE::BSScript::StackFrame* frame, std::uint32_t index)
        {
            if (!frame || index >= frame->size) {
                return nullptr;
            }
            const auto page = frame->GetPageForFrame();
            return std::addressof(frame->GetStackFrameVariable(index, page));
        }

        [[nodiscard]] RE::BGSMessage* ResolveMessageSelf(
            RE::BSScript::StackFrame* frame, VM* vm)
        {
            if (!frame || !vm || !frame->self.IsObject() || frame->self.IsNoneObject()) {
                return nullptr;
            }
            const auto object = frame->self.GetObject();
            if (!object) {
                return nullptr;
            }
            auto* policy = vm->GetObjectHandlePolicy1();
            if (!policy) {
                return nullptr;
            }
            const auto handle = object->GetHandle();
            if (handle == policy->EmptyHandle() || !policy->IsHandleObjectAvailable(handle) ||
                !policy->HandleIsType(RE::BGSMessage::FORMTYPE, handle)) {
                return nullptr;
            }
            return static_cast<RE::BGSMessage*>(
                policy->GetObjectForHandle(RE::BGSMessage::FORMTYPE, handle));
        }

        [[nodiscard]] CallResult DebugNotificationCall(
            NativeFunctionBase* self,
            const RE::BSTSmartPointer<Stack>& stack,
            RE::BSScript::ErrorLogger* logger,
            VM* vm,
            bool arg4)
        {
            const auto attribution = Attribution::Resolve(stack, vm);
#ifdef VNT_COVERAGE_DIAGNOSTICS
            SKSE::log::info("[source] Debug.Notification");
            Attribution::Log(attribution);
#endif
            NotificationContext::Scope scope({
                NotificationContext::Category::kPapyrus,
                attribution
            });
            return g_debugNotification.original(self, stack, logger, vm, arg4);
        }

        [[nodiscard]] CallResult ObjectReferenceAddToMapCall(
            NativeFunctionBase* self,
            const RE::BSTSmartPointer<Stack>& stack,
            RE::BSScript::ErrorLogger* logger,
            VM* vm,
            bool arg4)
        {
            auto* frame = FindFrame(stack, g_objectReferenceAddToMap.function);
            const auto attribution = Attribution::ResolveFromFrame(
                frame ? frame->previousFrame : nullptr,
                vm);
#ifdef VNT_COVERAGE_DIAGNOSTICS
            SKSE::log::info("[source] ObjectReference.AddToMap");
            Attribution::Log(attribution);
#endif
            NotificationContext::Scope scope({
                NotificationContext::Category::kPapyrus,
                attribution
            });
            return g_objectReferenceAddToMap.original(self, stack, logger, vm, arg4);
        }

        [[nodiscard]] CallResult ActorAddSpellCall(
            NativeFunctionBase* self,
            const RE::BSTSmartPointer<Stack>& stack,
            RE::BSScript::ErrorLogger* logger,
            VM* vm,
            bool arg4)
        {
            auto* frame = FindFrame(stack, g_actorAddSpell.function);
            auto* spellVariable = FrameVariable(frame, 0);
            auto* verboseVariable = FrameVariable(frame, 1);
            auto* spell = spellVariable ? spellVariable->Unpack<RE::SpellItem*>() : nullptr;
            const bool verbose = verboseVariable ? verboseVariable->Unpack<bool>() : true;

            if (!spell || !verbose) {
                return g_actorAddSpell.original(self, stack, logger, vm, arg4);
            }

            const auto attribution = Attribution::ResolveForm(spell);
#ifdef VNT_COVERAGE_DIAGNOSTICS
            SKSE::log::info(
                "[source] Actor.AddSpell form=0x{:08X} name={}",
                spell->GetFormID(),
                spell->GetName());
            Attribution::Log(attribution);
#endif
            NotificationContext::Scope scope({
                NotificationContext::Category::kSpellMagic,
                attribution
            });
            return g_actorAddSpell.original(self, stack, logger, vm, arg4);
        }

        [[nodiscard]] CallResult MessageShowCall(
            NativeFunctionBase* self,
            const RE::BSTSmartPointer<Stack>& stack,
            RE::BSScript::ErrorLogger* logger,
            VM* vm,
            bool arg4)
        {
            auto* frame = FindFrame(stack, g_messageShow.function);
            auto* message = ResolveMessageSelf(frame, vm);
            if (!message) {
                return g_messageShow.original(self, stack, logger, vm, arg4);
            }

            const auto attribution = Attribution::ResolveForm(message);
#ifdef VNT_COVERAGE_DIAGNOSTICS
            SKSE::log::info(
                "[source] Message.Show form=0x{:08X} name={} messageBox={}",
                message->GetFormID(),
                message->GetName(),
                message->flags.any(RE::BGSMessage::MessageFlag::kMessageBox));
            Attribution::Log(attribution);
#endif
            NotificationContext::Scope scope({
                NotificationContext::Category::kMessage,
                attribution
            });
            return g_messageShow.original(self, stack, logger, vm, arg4);
        }

        [[nodiscard]] bool PatchFunction(
            HookState& state, Function* function, CallFunction replacement)
        {
            if (!function || !replacement) {
                return false;
            }

            auto* nativeFunction = static_cast<NativeFunctionBase*>(function);
            auto** vtableLocation = reinterpret_cast<std::uintptr_t**>(nativeFunction);
            auto* originalVTable = *vtableLocation;
            if (!originalVTable) {
                return false;
            }

            state.vtable[0] = originalVTable[-1];
            std::copy_n(
                originalVTable,
                kNativeFunctionVTableEntries,
                state.vtable.begin() + 1);
            state.original = reinterpret_cast<CallFunction>(originalVTable[kCallSlot]);
            state.function = function;
            if (!state.original) {
                return false;
            }

            state.vtable[kCallSlot + 1] = reinterpret_cast<std::uintptr_t>(replacement);
            *vtableLocation = state.vtable.data() + 1;
            return true;
        }
    }

    bool Install()
    {
        if (g_installed) {
            return true;
        }

        auto* vm = VM::GetSingleton();
        if (!vm) {
            SKSE::log::error("Papyrus notification tagging unavailable: VM unavailable");
            return false;
        }

        auto* debugNotification = FindGlobalFunction(vm, "Debug"sv, "Notification"sv);
        auto* actorAddSpell = FindMemberFunction(vm, "Actor"sv, "AddSpell"sv);
        auto* messageShow = FindMemberFunction(vm, "Message"sv, "Show"sv);
        auto* objectReferenceAddToMap = FindMemberFunction(vm, "ObjectReference"sv, "AddToMap"sv);

        bool success = true;
        if (!PatchFunction(g_debugNotification, debugNotification, &DebugNotificationCall)) {
            SKSE::log::error("Debug.Notification tagging unavailable: hook could not be installed");
            success = false;
        }
        if (!PatchFunction(g_actorAddSpell, actorAddSpell, &ActorAddSpellCall)) {
            SKSE::log::warn("Actor.AddSpell notification tagging unavailable: hook could not be installed");
        }
        if (!PatchFunction(g_messageShow, messageShow, &MessageShowCall)) {
            SKSE::log::warn("Message.Show notification tagging unavailable: hook could not be installed");
        }
        if (!PatchFunction(
                g_objectReferenceAddToMap,
                objectReferenceAddToMap,
                &ObjectReferenceAddToMapCall)) {
            SKSE::log::warn("ObjectReference.AddToMap notification tagging unavailable: hook could not be installed");
        }

        g_installed = success;
        if (success) {
            SKSE::log::debug("Papyrus hooks installed");
        }
        return success;
    }
}
