#include "EmbeddedData.h"

#include "Resource.h"

#include <Windows.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace
{
    [[nodiscard]] std::string_view GetResource(WORD resourceID) noexcept
    {
        constexpr WORD rawDataResourceType = 10;
        const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
        const auto resource = FindResourceW(
            module, MAKEINTRESOURCEW(resourceID), MAKEINTRESOURCEW(rawDataResourceType));
        if (!resource) {
            return {};
        }

        const auto size = SizeofResource(module, resource);
        const auto loadedResource = LoadResource(module, resource);
        if (size == 0 || !loadedResource) {
            return {};
        }

        const auto* data = static_cast<const char*>(LockResource(loadedResource));
        return data ? std::string_view(data, size) : std::string_view{};
    }
}

namespace VariousNotificationTags::EmbeddedData
{
    std::string_view GetTagDeck() noexcept
    {
        return GetResource(IDR_VXT_TAG_DECK);
    }

    std::string_view GetOfficialTagDeck() noexcept
    {
        return GetResource(IDR_VXT_OFFICIAL_TAG_DECK);
    }

    std::string_view GetTagAliases() noexcept
    {
        return GetResource(IDR_VXT_TAG_ALIASES);
    }

    std::string_view GetEnglishStopWords() noexcept
    {
        return GetResource(IDR_VNT_ENGLISH_STOPWORDS);
    }

    std::string_view GetDomainStopWords() noexcept
    {
        return GetResource(IDR_VNT_DOMAIN_STOPWORDS);
    }
}
