#pragma once

#include <string>

namespace AddressContextActions {

// Clipboard text often carries a trailing newline from another app. Preserve the
// address itself, but remove surrounding whitespace before URL/search normalization.
inline std::wstring TrimClipboardAddress(const std::wstring& text)
{
    constexpr const wchar_t* kWhitespace = L" \t\r\n";
    const size_t first = text.find_first_not_of(kWhitespace);
    if (first == std::wstring::npos) return {};
    const size_t last = text.find_last_not_of(kWhitespace);
    return text.substr(first, last - first + 1);
}

} // namespace AddressContextActions
