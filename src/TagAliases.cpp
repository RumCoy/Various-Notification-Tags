#include "TagAliases.h"

#include <toml++/toml.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace VxTTagAliases
{
    ParseResult Parse(std::string_view source)
    {
        const toml::table root = toml::parse(source);

        const auto version = root["SchemaVersion"].value<std::int64_t>();
        if (!version || *version != 1) {
            throw std::runtime_error("unsupported Tag Aliases schema version");
        }

        ParseResult result;
        const auto* groupsNode = root.get("AliasGroup");
        if (root.size() != (groupsNode ? 2u : 1u)) {
            throw std::runtime_error("unexpected Tag Aliases root fields");
        }
        if (!groupsNode) {
            return result;
        }
        const auto* groups = groupsNode->as_array();
        if (!groups) {
            throw std::runtime_error("AliasGroup must be an array");
        }

        result.groups.reserve(groups->size());
        for (const auto& groupNode : *groups) {
            const auto* groupTable = groupNode.as_table();
            if (!groupTable) {
                throw std::runtime_error("AliasGroup entry must be a table");
            }
            const auto* termsNode = groupTable->get("Terms");
            const auto* termsArray = termsNode ? termsNode->as_array() : nullptr;
            if (!termsArray || termsArray->size() < 2) {
                throw std::runtime_error("AliasGroup.Terms must contain at least two strings");
            }

            std::vector<std::string> terms;
            terms.reserve(termsArray->size());
            for (const auto& termNode : *termsArray) {
                const auto term = termNode.value<std::string>();
                if (!term || term->empty()) {
                    throw std::runtime_error("AliasGroup.Terms must contain nonempty strings");
                }
                terms.push_back(*term);
            }
            result.groups.push_back(std::move(terms));
        }
        return result;
    }
}
