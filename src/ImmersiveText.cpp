#include "ImmersiveText.h"

#include "EmbeddedData.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace VariousNotificationTags::ImmersiveText
{
    namespace
    {
        [[nodiscard]] bool IsAsciiUpper(char32_t ch) noexcept
        {
            return ch >= U'A' && ch <= U'Z';
        }

        [[nodiscard]] bool IsAsciiLower(char32_t ch) noexcept
        {
            return ch >= U'a' && ch <= U'z';
        }

        [[nodiscard]] bool IsAsciiAlpha(char32_t ch) noexcept
        {
            return IsAsciiUpper(ch) || IsAsciiLower(ch);
        }

        [[nodiscard]] bool IsAsciiDigit(char32_t ch) noexcept
        {
            return ch >= U'0' && ch <= U'9';
        }

        [[nodiscard]] bool IsUtf8Continuation(std::uint8_t byte) noexcept
        {
            return (byte & 0xC0u) == 0x80u;
        }

        [[nodiscard]] bool TryDecodeUtf8(
            std::string_view text,
            std::size_t index,
            char32_t& codePoint,
            std::size_t& width) noexcept
        {
            const auto byte0 = static_cast<std::uint8_t>(text[index]);
            const auto remaining = text.size() - index;

            if (byte0 >= 0xC2u && byte0 <= 0xDFu && remaining >= 2) {
                const auto byte1 = static_cast<std::uint8_t>(text[index + 1]);
                if (!IsUtf8Continuation(byte1)) {
                    return false;
                }
                codePoint = static_cast<char32_t>(
                    ((byte0 & 0x1Fu) << 6u) |
                    (byte1 & 0x3Fu));
                width = 2;
                return true;
            }

            if (byte0 >= 0xE0u && byte0 <= 0xEFu && remaining >= 3) {
                const auto byte1 = static_cast<std::uint8_t>(text[index + 1]);
                const auto byte2 = static_cast<std::uint8_t>(text[index + 2]);
                if (!IsUtf8Continuation(byte1) || !IsUtf8Continuation(byte2)) {
                    return false;
                }
                if ((byte0 == 0xE0u && byte1 < 0xA0u) ||
                    (byte0 == 0xEDu && byte1 >= 0xA0u)) {
                    return false;
                }
                codePoint = static_cast<char32_t>(
                    ((byte0 & 0x0Fu) << 12u) |
                    ((byte1 & 0x3Fu) << 6u) |
                    (byte2 & 0x3Fu));
                width = 3;
                return true;
            }

            if (byte0 >= 0xF0u && byte0 <= 0xF4u && remaining >= 4) {
                const auto byte1 = static_cast<std::uint8_t>(text[index + 1]);
                const auto byte2 = static_cast<std::uint8_t>(text[index + 2]);
                const auto byte3 = static_cast<std::uint8_t>(text[index + 3]);
                if (!IsUtf8Continuation(byte1) ||
                    !IsUtf8Continuation(byte2) ||
                    !IsUtf8Continuation(byte3)) {
                    return false;
                }
                if ((byte0 == 0xF0u && byte1 < 0x90u) ||
                    (byte0 == 0xF4u && byte1 >= 0x90u)) {
                    return false;
                }
                codePoint = static_cast<char32_t>(
                    ((byte0 & 0x07u) << 18u) |
                    ((byte1 & 0x3Fu) << 12u) |
                    ((byte2 & 0x3Fu) << 6u) |
                    (byte3 & 0x3Fu));
                width = 4;
                return true;
            }

            return false;
        }

        [[nodiscard]] char32_t DecodeWindows1252(std::uint8_t byte) noexcept
        {
            if (byte < 0x80u || byte >= 0xA0u) {
                return static_cast<char32_t>(byte);
            }

            static constexpr std::array<char32_t, 32> mapping{
                U'\u20AC', U'\u0081', U'\u201A', U'\u0192',
                U'\u201E', U'\u2026', U'\u2020', U'\u2021',
                U'\u02C6', U'\u2030', U'\u0160', U'\u2039',
                U'\u0152', U'\u008D', U'\u017D', U'\u008F',
                U'\u0090', U'\u2018', U'\u2019', U'\u201C',
                U'\u201D', U'\u2022', U'\u2013', U'\u2014',
                U'\u02DC', U'\u2122', U'\u0161', U'\u203A',
                U'\u0153', U'\u009D', U'\u017E', U'\u0178'
            };
            return mapping[byte - 0x80u];
        }

        [[nodiscard]] std::vector<char32_t> DecodeText(std::string_view text)
        {
            std::vector<char32_t> decoded;
            decoded.reserve(text.size());

            for (std::size_t index = 0; index < text.size();) {
                const auto byte = static_cast<std::uint8_t>(text[index]);
                if (byte < 0x80u) {
                    decoded.push_back(static_cast<char32_t>(byte));
                    ++index;
                    continue;
                }

                char32_t codePoint{};
                std::size_t width{};
                if (TryDecodeUtf8(text, index, codePoint, width)) {
                    decoded.push_back(codePoint);
                    index += width;
                    continue;
                }

                decoded.push_back(DecodeWindows1252(byte));
                ++index;
            }
            return decoded;
        }

        [[nodiscard]] bool IsWhitespace(char32_t ch) noexcept
        {
            switch (ch) {
            case U' ':
            case U'\t':
            case U'\n':
            case U'\r':
            case U'\f':
            case U'\v':
            case U'\u00A0':
            case U'\u1680':
            case U'\u2028':
            case U'\u2029':
            case U'\u202F':
            case U'\u205F':
            case U'\u3000':
                return true;
            default:
                return ch >= U'\u2000' && ch <= U'\u200A';
            }
        }

        [[nodiscard]] bool IsApostrophe(char32_t ch) noexcept
        {
            return ch == U'\'' || ch == U'\u2018' || ch == U'\u2019' ||
                   ch == U'\u02BC' || ch == U'\uFF07';
        }

        [[nodiscard]] bool IsLatinLetter(char32_t ch) noexcept
        {
            if (IsAsciiAlpha(ch)) {
                return true;
            }
            if ((ch >= U'\u00C0' && ch <= U'\u00D6') ||
                (ch >= U'\u00D8' && ch <= U'\u00F6') ||
                (ch >= U'\u00F8' && ch <= U'\u00FF')) {
                return true;
            }
            return ch == U'\u00AA' || ch == U'\u00B5' || ch == U'\u00BA' ||
                   ch == U'\u0152' || ch == U'\u0153' ||
                   ch == U'\u0160' || ch == U'\u0161' ||
                   ch == U'\u0178' || ch == U'\u017D' || ch == U'\u017E' ||
                   ch == U'\u0192';
        }

        [[nodiscard]] bool IsCoreWordCharacter(char32_t ch) noexcept
        {
            if (IsAsciiDigit(ch) || IsLatinLetter(ch)) {
                return true;
            }
            if (ch < 0x80u || IsWhitespace(ch) ||
                (ch >= 0x80u && ch <= 0x9Fu)) {
                return false;
            }
            if (ch >= 0x00A0u && ch <= 0x00BFu) {
                return false;
            }
            if (ch == U'\u00D7' || ch == U'\u00F7' ||
                ch == U'\u02C6' || ch == U'\u02DC') {
                return false;
            }
            if ((ch >= 0x2000u && ch <= 0x206Fu) ||
                (ch >= 0x20A0u && ch <= 0x20CFu) ||
                (ch >= 0x2100u && ch <= 0x214Fu) ||
                (ch >= 0x2190u && ch <= 0x2BFFu)) {
                return false;
            }
            return true;
        }

        [[nodiscard]] char32_t LowerCodePoint(char32_t ch) noexcept
        {
            if (IsAsciiUpper(ch)) {
                return ch + (U'a' - U'A');
            }
            if ((ch >= U'\u00C0' && ch <= U'\u00D6') ||
                (ch >= U'\u00D8' && ch <= U'\u00DE')) {
                return ch + 0x20;
            }
            switch (ch) {
            case U'\u0152':
                return U'\u0153';
            case U'\u0160':
                return U'\u0161';
            case U'\u0178':
                return U'\u00FF';
            case U'\u017D':
                return U'\u017E';
            default:
                return ch;
            }
        }

        void AppendUtf8(std::string& output, char32_t ch)
        {
            if (ch <= 0x7Fu) {
                output.push_back(static_cast<char>(ch));
            } else if (ch <= 0x7FFu) {
                output.push_back(static_cast<char>(0xC0u | ((ch >> 6u) & 0x1Fu)));
                output.push_back(static_cast<char>(0x80u | (ch & 0x3Fu)));
            } else if (ch <= 0xFFFFu) {
                output.push_back(static_cast<char>(0xE0u | ((ch >> 12u) & 0x0Fu)));
                output.push_back(static_cast<char>(0x80u | ((ch >> 6u) & 0x3Fu)));
                output.push_back(static_cast<char>(0x80u | (ch & 0x3Fu)));
            } else {
                output.push_back(static_cast<char>(0xF0u | ((ch >> 18u) & 0x07u)));
                output.push_back(static_cast<char>(0x80u | ((ch >> 12u) & 0x3Fu)));
                output.push_back(static_cast<char>(0x80u | ((ch >> 6u) & 0x3Fu)));
                output.push_back(static_cast<char>(0x80u | (ch & 0x3Fu)));
            }
        }

        [[nodiscard]] std::vector<std::u32string> SurfaceWords(std::string_view text)
        {
            const auto decoded = DecodeText(text);
            std::vector<std::u32string> words;
            std::size_t index = 0;
            while (index < decoded.size()) {
                while (index < decoded.size() && !IsCoreWordCharacter(decoded[index])) {
                    ++index;
                }
                if (index >= decoded.size()) {
                    break;
                }

                std::u32string word;
                while (index < decoded.size()) {
                    const auto ch = decoded[index];
                    if (IsCoreWordCharacter(ch)) {
                        word.push_back(ch);
                        ++index;
                        continue;
                    }
                    if (IsApostrophe(ch) && !word.empty() && index + 1 < decoded.size() &&
                        IsCoreWordCharacter(decoded[index + 1])) {
                        word.push_back(U'\'');
                        ++index;
                        continue;
                    }
                    break;
                }
                if (!word.empty()) {
                    words.push_back(std::move(word));
                }
            }
            return words;
        }

        [[nodiscard]] std::string NormalizeWord(std::u32string_view word)
        {
            std::string normalized;
            normalized.reserve(word.size());
            for (auto ch : word) {
                if (ch == U'\'') {
                    normalized.push_back('\'');
                } else {
                    AppendUtf8(normalized, LowerCodePoint(ch));
                }
            }
            return normalized;
        }

        [[nodiscard]] std::string CompactWord(std::u32string_view word)
        {
            std::string compact;
            compact.reserve(word.size());
            for (const auto ch : word) {
                if (IsCoreWordCharacter(ch)) {
                    AppendUtf8(compact, LowerCodePoint(ch));
                }
            }
            return compact;
        }

        [[nodiscard]] std::string Compact(std::string_view value)
        {
            std::string compact;
            compact.reserve(value.size());
            for (const auto ch : DecodeText(value)) {
                if (IsCoreWordCharacter(ch)) {
                    AppendUtf8(compact, LowerCodePoint(ch));
                }
            }
            return compact;
        }

        void AddUnique(
            std::vector<std::string>& tokens,
            std::unordered_set<std::string>& seen,
            std::string token)
        {
            if (!token.empty() && seen.insert(token).second) {
                tokens.push_back(std::move(token));
            }
        }

        [[nodiscard]] bool IsPureNumber(std::u32string_view word) noexcept
        {
            return !word.empty() && std::all_of(
                word.begin(), word.end(), [](char32_t ch) { return IsAsciiDigit(ch); });
        }

        void AddCamelParts(
            std::u32string_view word,
            std::vector<std::string>& tokens,
            std::unordered_set<std::string>& seen)
        {
            if (std::find(word.begin(), word.end(), U'\'') != word.end()) {
                return;
            }

            std::size_t begin = 0;
            const auto addPart = [&](std::size_t end) {
                if (end <= begin) {
                    return;
                }
                const auto part = word.substr(begin, end - begin);
                if (!IsPureNumber(part)) {
                    AddUnique(tokens, seen, NormalizeWord(part));
                }
            };

            for (std::size_t index = 1; index < word.size(); ++index) {
                const auto previous = word[index - 1];
                const auto current = word[index];
                const auto next = index + 1 < word.size() ? word[index + 1] : U'\0';

                const bool lowerToUpper = IsAsciiLower(previous) && IsAsciiUpper(current);
                const bool acronymToWord = IsAsciiUpper(previous) && IsAsciiUpper(current) &&
                    next != U'\0' && IsAsciiLower(next);
                const bool alphaDigitBoundary =
                    (IsAsciiAlpha(previous) && IsAsciiDigit(current)) ||
                    (IsAsciiDigit(previous) && IsAsciiAlpha(current));
                if (lowerToUpper || acronymToWord || alphaDigitBoundary) {
                    addPart(index);
                    begin = index;
                }
            }
            addPart(word.size());
        }

        [[nodiscard]] bool WordsEquivalent(std::string_view left, std::string_view right)
        {
            if (left == right) {
                return true;
            }

            const auto optionalTerminalS = [](std::string_view shorter, std::string_view longer) {
                return shorter.size() + 1 == longer.size() &&
                    longer.ends_with('s') &&
                    (longer.size() < 2 || longer[longer.size() - 2] != 's') &&
                    shorter == longer.substr(0, longer.size() - 1);
            };
            return optionalTerminalS(left, right) || optionalTerminalS(right, left);
        }

        void AddStopWords(
            std::string_view source,
            std::unordered_set<std::string>& destination)
        {
            std::size_t begin = 0;
            while (begin < source.size()) {
                const auto newline = source.find('\n', begin);
                const auto end = newline == std::string_view::npos ? source.size() : newline;
                auto word = source.substr(begin, end - begin);
                if (!word.empty() && word.back() == '\r') {
                    word.remove_suffix(1);
                }
                while (!word.empty() && (word.front() == ' ' || word.front() == '\t')) {
                    word.remove_prefix(1);
                }
                while (!word.empty() && (word.back() == ' ' || word.back() == '\t')) {
                    word.remove_suffix(1);
                }
                if (!word.empty() && !word.starts_with('#')) {
                    for (auto token : IdentityTokens(word)) {
                        destination.insert(std::move(token));
                    }
                }
                if (newline == std::string_view::npos) {
                    break;
                }
                begin = newline + 1;
            }
        }

        [[nodiscard]] const std::unordered_set<std::string>& StopWords()
        {
            static const auto words = [] {
                std::unordered_set<std::string> result;
                AddStopWords(EmbeddedData::GetEnglishStopWords(), result);
                AddStopWords(EmbeddedData::GetDomainStopWords(), result);
                return result;
            }();
            return words;
        }
    }

    std::string PluginStem(std::string_view filename)
    {
        const auto extension = filename.find_last_of('.');
        if (extension == std::string_view::npos) {
            return std::string(filename);
        }

        const auto suffix = filename.substr(extension);
        const auto extensionEquals = [suffix](std::string_view expected) {
            if (suffix.size() != expected.size()) {
                return false;
            }
            for (std::size_t index = 0; index < suffix.size(); ++index) {
                const auto ch = suffix[index];
                const auto lowered = ch >= 'A' && ch <= 'Z' ?
                    static_cast<char>(ch + ('a' - 'A')) : ch;
                if (lowered != expected[index]) {
                    return false;
                }
            }
            return true;
        };
        if (extensionEquals(".esp") || extensionEquals(".esm") || extensionEquals(".esl")) {
            filename = filename.substr(0, extension);
        }
        return std::string(filename);
    }

    std::vector<std::string> IdentityTokens(std::string_view text)
    {
        std::vector<std::string> tokens;
        std::unordered_set<std::string> seen;
        for (const auto& word : SurfaceWords(text)) {
            auto normalized = NormalizeWord(word);
            if (!IsPureNumber(word)) {
                AddUnique(tokens, seen, normalized);
            }

            if (normalized.size() > 2 && normalized.ends_with("'s")) {
                AddUnique(tokens, seen, normalized.substr(0, normalized.size() - 2));
            }
            AddCamelParts(word, tokens, seen);
        }
        return tokens;
    }

    bool IsStopWord(std::string_view token)
    {
        const auto words = SurfaceWords(token);
        if (words.size() != 1) {
            return false;
        }
        return StopWords().contains(NormalizeWord(words.front()));
    }

    std::vector<std::string> FuzzyTokens(std::string_view text)
    {
        std::vector<std::string> tokens;
        for (auto token : IdentityTokens(text)) {
            if (!IsStopWord(token)) {
                tokens.push_back(std::move(token));
            }
        }
        return tokens;
    }

    StructuralReason StructuralSuppression(std::string_view text)
    {
        const auto decoded = DecodeText(text);
        if (std::find(decoded.begin(), decoded.end(), U':') != decoded.end()) {
            return StructuralReason::kColon;
        }

        std::size_t begin = 0;
        while (begin < decoded.size() && IsWhitespace(decoded[begin])) {
            ++begin;
        }
        std::size_t end = decoded.size();
        while (end > begin && IsWhitespace(decoded[end - 1])) {
            --end;
        }
        if (end - begin < 3) {
            return StructuralReason::kNone;
        }

        const auto hasNonWhitespace = [&decoded](std::size_t first, std::size_t last) {
            return std::any_of(
                decoded.begin() + static_cast<std::ptrdiff_t>(first),
                decoded.begin() + static_cast<std::ptrdiff_t>(last),
                [](char32_t ch) { return !IsWhitespace(ch); });
        };

        char32_t closing = U'\0';
        switch (decoded[begin]) {
        case U'[':
            closing = U']';
            break;
        case U'(':
            closing = U')';
            break;
        case U'{':
            closing = U'}';
            break;
        default:
            break;
        }
        if (closing != U'\0') {
            const auto found = std::find(decoded.begin() + static_cast<std::ptrdiff_t>(begin + 1),
                decoded.begin() + static_cast<std::ptrdiff_t>(end), closing);
            if (found != decoded.begin() + static_cast<std::ptrdiff_t>(end)) {
                const auto closeIndex = static_cast<std::size_t>(found - decoded.begin());
                if (hasNonWhitespace(begin + 1, closeIndex)) {
                    return StructuralReason::kLeadingWrapper;
                }
            }
        }

        char32_t opening = U'\0';
        switch (decoded[end - 1]) {
        case U']':
            opening = U'[';
            break;
        case U')':
            opening = U'(';
            break;
        case U'}':
            opening = U'{';
            break;
        default:
            break;
        }
        if (opening == U'\0') {
            return StructuralReason::kNone;
        }

        for (std::size_t index = end - 1; index > begin; --index) {
            if (decoded[index - 1] == opening && hasNonWhitespace(index, end - 1)) {
                return StructuralReason::kTrailingWrapper;
            }
        }
        return StructuralReason::kNone;
    }

    const char* StructuralReasonName(StructuralReason reason) noexcept
    {
        switch (reason) {
        case StructuralReason::kNone:
            return "none";
        case StructuralReason::kColon:
            return "colon";
        case StructuralReason::kLeadingWrapper:
            return "leading-wrapper";
        case StructuralReason::kTrailingWrapper:
            return "trailing-wrapper";
        }
        return "unknown";
    }

    bool ContainsIdentity(std::string_view visibleText, std::string_view identity)
    {
        const auto needle = Compact(identity);
        if (needle.empty()) {
            return false;
        }

        const auto words = SurfaceWords(visibleText);
        for (std::size_t start = 0; start < words.size(); ++start) {
            std::string candidate;
            for (std::size_t end = start; end < words.size(); ++end) {
                candidate += CompactWord(words[end]);
                if (WordsEquivalent(candidate, needle)) {
                    return true;
                }
                if (candidate.size() > needle.size() + 1) {
                    break;
                }
            }
        }
        return false;
    }

    bool ContainsLabel(std::string_view visibleText, std::string_view label)
    {
        const auto visibleWords = SurfaceWords(visibleText);
        const auto labelWords = SurfaceWords(label);
        if (labelWords.empty() || labelWords.size() > visibleWords.size()) {
            return false;
        }

        std::vector<std::string> normalizedVisible;
        normalizedVisible.reserve(visibleWords.size());
        for (const auto& word : visibleWords) {
            normalizedVisible.push_back(NormalizeWord(word));
        }

        std::vector<std::string> normalizedLabel;
        normalizedLabel.reserve(labelWords.size());
        for (const auto& word : labelWords) {
            normalizedLabel.push_back(NormalizeWord(word));
        }

        for (std::size_t start = 0; start + normalizedLabel.size() <= normalizedVisible.size(); ++start) {
            bool matches = true;
            for (std::size_t offset = 0; offset < normalizedLabel.size(); ++offset) {
                if (!WordsEquivalent(normalizedVisible[start + offset], normalizedLabel[offset])) {
                    matches = false;
                    break;
                }
            }
            if (matches) {
                return true;
            }
        }
        return false;
    }

    std::optional<std::string> FindAnyToken(
        std::string_view visibleText,
        const std::vector<std::string>& candidates)
    {
        if (candidates.empty()) {
            return std::nullopt;
        }

        const auto visibleTokens = IdentityTokens(visibleText);
        for (const auto& candidate : candidates) {
            for (const auto& normalizedCandidate : IdentityTokens(candidate)) {
                for (const auto& visible : visibleTokens) {
                    if (WordsEquivalent(normalizedCandidate, visible)) {
                        return normalizedCandidate;
                    }
                }
            }
        }
        return std::nullopt;
    }

    bool ContainsAnyToken(
        std::string_view visibleText,
        const std::vector<std::string>& candidates)
    {
        return FindAnyToken(visibleText, candidates).has_value();
    }
}
