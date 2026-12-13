#pragma once

#include "Attribution.h"

#include <string>
#include <string_view>

namespace VariousNotificationTags::TagResolver
{
    enum class Action
    {
        kTag,
        kPassUnattributed,
        kPassOfficial,
        kPassConfig
    };

    struct Decision
    {
        Action action{ Action::kPassUnattributed };
        std::string tag;
        std::string plugin;
        std::string basis;
    };

    [[nodiscard]] Decision Evaluate(const Attribution::Decision& attribution);
    [[nodiscard]] std::string_view ActionName(Action action);
}
