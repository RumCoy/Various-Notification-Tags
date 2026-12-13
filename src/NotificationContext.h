#pragma once

#include "Attribution.h"

#include <optional>
#include <string_view>

namespace VariousNotificationTags::NotificationContext
{
    enum class Category
    {
        kPapyrus,
        kSpellMagic,
        kMessage
    };

    struct Context
    {
        Category category{ Category::kPapyrus };
        Attribution::Decision attribution;
    };

    class Scope
    {
    public:
        explicit Scope(Context context);
        ~Scope();

        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
        Scope(Scope&&) = delete;
        Scope& operator=(Scope&&) = delete;

    private:
        std::optional<Context> previous_;
    };

    [[nodiscard]] const Context* Current() noexcept;
    [[nodiscard]] std::string_view CategoryName(Category category) noexcept;
}
