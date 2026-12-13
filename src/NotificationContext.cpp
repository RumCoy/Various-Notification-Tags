#include "NotificationContext.h"

#include <memory>
#include <utility>

using namespace std::literals;

namespace VariousNotificationTags::NotificationContext
{
    namespace
    {
        thread_local std::optional<Context> g_current;
    }

    Scope::Scope(Context context) :
        previous_(std::move(g_current))
    {
        g_current = std::move(context);
    }

    Scope::~Scope()
    {
        g_current = std::move(previous_);
    }

    const Context* Current() noexcept
    {
        return g_current ? std::addressof(*g_current) : nullptr;
    }

    std::string_view CategoryName(Category category) noexcept
    {
        switch (category) {
        case Category::kPapyrus:
            return "papyrus"sv;
        case Category::kSpellMagic:
            return "spell-magic"sv;
        case Category::kMessage:
            return "message"sv;
        }
        return "unknown"sv;
    }
}
