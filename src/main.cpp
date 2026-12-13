#include "Config.h"
#include "EmbeddedData.h"
#include "ImmersiveIdentity.h"
#include "MagicNotificationSources.h"
#include "Menu.h"
#include "NativeNotificationHook.h"
#include "PapyrusNotificationSources.h"
#include "VxTTagDeckVersion.h"
#include "VxTResource.h"

#include <RE/Skyrim.h>
#include <string>
#include <SKSE/SKSE.h>
#include <spdlog/spdlog.h>

namespace
{
    void LogRuntimeEnvironment(const SKSE::LoadInterface* skse)
    {
        const auto runtimeVersion = skse->RuntimeVersion();
        const auto skseVersion = REL::Version::unpack(skse->SKSEVersion());
        SKSE::log::info(
            "Skyrim runtime: {}.{}.{}",
            runtimeVersion.major(), runtimeVersion.minor(), runtimeVersion.patch());
        SKSE::log::info(
            "SKSE: {}.{}.{}",
            skseVersion.major(), skseVersion.minor(), skseVersion.patch());
    }

    void OnSKSEMessage(SKSE::MessagingInterface::Message* message)
    {
        if (!message || message->type != SKSE::MessagingInterface::kDataLoaded) {
            return;
        }

        const auto tagDeck = VariousNotificationTags::EmbeddedData::GetTagDeck();
        const auto officialTagDeck = VariousNotificationTags::EmbeddedData::GetOfficialTagDeck();
        if (tagDeck.empty() || officialTagDeck.empty()) {
            SKSE::log::critical("VNT initialization stopped: embedded Tag Deck data missing");
            return;
        }

        const VxTResource::Snapshot embeddedResource{
            .revision = VXT_TAG_DECK_DATA_REVISION,
            .tagDeck = std::string(tagDeck),
            .officialTagDeck = std::string(officialTagDeck),
            .tagAliases = std::string(VariousNotificationTags::EmbeddedData::GetTagAliases())
        };
        auto& config = VariousNotificationTags::Config::GetSingleton();
        VariousNotificationTags::ImmersiveIdentity::InitializationResult identity{};
        const bool loaded = VxTResource::Load(embeddedResource,
            [&](const VxTResource::Snapshot& snapshot, bool isExternal) {
                if (!config.Load(
                        snapshot.tagDeck,
                        snapshot.officialTagDeck,
                        "Data/SKSE/Plugins/VariousNotificationTags_UserConfig.toml",
                        "Data/SKSE/Plugins/VariousNotificationTags_tempCache.toml",
                        isExternal)) {
                    return false;
                }
                identity = VariousNotificationTags::ImmersiveIdentity::Initialize(
                    config.MergedTagDeck(), snapshot.tagAliases);
                return !isExternal || identity.tagAliasesLoaded;
            });
        if (!loaded) return;

        if (!identity.tagAliasesLoaded) {
            SKSE::log::warn(
                "Tag alias matching disabled: selected Tag Aliases unavailable");
        }
        if (!identity.deckIdentitiesLoaded) {
            SKSE::log::warn(
                "Alternate tag identity matching disabled: Tag Deck identity data unavailable");
        }
        if (!identity.fuzzyEnabled) {
            SKSE::log::warn(
                "Immersive fuzzy identity matching disabled: embedded stopword data missing");
        }

        if (!VariousNotificationTags::NativeNotificationHook::Install()) {
            SKSE::log::critical("VNT initialization stopped: notification hook unavailable");
            return;
        }
        (void)VariousNotificationTags::PapyrusNotificationSources::Install();
        (void)VariousNotificationTags::MagicNotificationSources::Install();
        VariousNotificationTags::Menu::Register();
        SKSE::log::info("VNT initialized");
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse)
{
    SKSE::Init(skse);
    spdlog::set_pattern("[%T.%e] [%=5t] [%l] %v");

#ifdef VXT_DEVELOPMENT_LOGGING
    if (auto logger = spdlog::default_logger()) {
        logger->set_level(spdlog::level::debug);
        logger->flush_on(spdlog::level::debug);
    }
#endif

#ifdef VNT_COVERAGE_DIAGNOSTICS
    SKSE::log::info("Build: {}", VNT_GIT_SHA);
#elif defined(VXT_DEVELOPMENT_LOGGING)
    SKSE::log::debug("Build: {}", VNT_GIT_SHA);
#endif

    LogRuntimeEnvironment(skse);
    SKSE::log::info("VxT Tag Deck commit: {}", VXT_TAG_DECK_SHA);

    SKSE::AllocTrampoline(1u << 6);
#ifdef VNT_COVERAGE_DIAGNOSTICS
    SKSE::log::info("Coverage diagnostics enabled");
#endif

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnSKSEMessage)) {
        SKSE::log::critical("VNT initialization failed: SKSE messaging registration unavailable");
        return false;
    }

    return true;
}
