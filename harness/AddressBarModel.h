#pragma once

#include <string>
#include <string_view>

namespace AddressBar {

inline bool IsAsciiSpace(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
}

inline std::wstring Trim(std::wstring_view value)
{
    while (!value.empty() && IsAsciiSpace(value.front()))
        value.remove_prefix(1);
    while (!value.empty() && IsAsciiSpace(value.back()))
        value.remove_suffix(1);
    return std::wstring(value);
}

inline std::wstring LowerAscii(std::wstring_view value)
{
    std::wstring result(value);
    for (wchar_t& c : result) {
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return result;
}

inline bool StartsWith(std::wstring_view value, std::wstring_view prefix)
{
    return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

inline bool IsLocalhost(std::wstring_view value)
{
    const std::wstring lower = LowerAscii(value);
    if (!StartsWith(lower, L"localhost"))
        return false;
    return lower.size() == 9 || lower[9] == L':' || lower[9] == L'/' || lower[9] == L'?' || lower[9] == L'#';
}

inline bool IsIpv6Literal(std::wstring_view value)
{
    return value.size() >= 2 && value.front() == L'[' && value.find(L']') != std::wstring_view::npos;
}

inline bool LooksLikeUrl(std::wstring_view value)
{
    if (value.find(L"://") != std::wstring_view::npos || IsLocalhost(value) || IsIpv6Literal(value))
        return true;
    if (value.find_first_of(L" \t\r\n") != std::wstring_view::npos)
        return false;
    return value.find(L'.') != std::wstring_view::npos;
}

inline void AppendUtf8(std::string& output, unsigned int codePoint)
{
    if (codePoint <= 0x7f) {
        output.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else if (codePoint <= 0xffff) {
        output.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else {
        output.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    }
}

inline std::string PercentEncodeQuery(std::wstring_view value)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string utf8;
    for (size_t i = 0; i < value.size(); ++i) {
        unsigned int codePoint = static_cast<unsigned int>(value[i]);
        if (codePoint >= 0xd800 && codePoint <= 0xdbff && i + 1 < value.size()) {
            const unsigned int low = static_cast<unsigned int>(value[i + 1]);
            if (low >= 0xdc00 && low <= 0xdfff) {
                codePoint = 0x10000 + ((codePoint - 0xd800) << 10) + (low - 0xdc00);
                ++i;
            }
        }
        AppendUtf8(utf8, codePoint);
    }

    std::string encoded;
    encoded.reserve(utf8.size() * 3);
    for (unsigned char c : utf8) {
        const bool unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
        if (unreserved) {
            encoded.push_back(static_cast<char>(c));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[c >> 4]);
            encoded.push_back(hex[c & 0x0f]);
        }
    }
    return encoded;
}

inline std::wstring PercentEncodeUrlSpaces(std::wstring_view value)
{
    std::wstring encoded;
    encoded.reserve(value.size());
    for (wchar_t c : value) {
        if (c == L' ')
            encoded += L"%20";
        else if (c == L'\t' || c == L'\r' || c == L'\n')
            encoded += L"%20";
        else
            encoded.push_back(c);
    }
    return encoded;
}

inline std::wstring Normalize(std::wstring_view raw, std::wstring_view searchPrefix)
{
    std::wstring value = Trim(raw);
    if (value.empty())
        return L"about:home";

    const std::wstring lower = LowerAscii(value);
    if (StartsWith(lower, L"about:"))
        return value;

    if (!LooksLikeUrl(value)) {
        const std::string query = PercentEncodeQuery(value);
        return std::wstring(searchPrefix) + std::wstring(query.begin(), query.end());
    }

    if (value.find(L"://") == std::wstring::npos)
        value = L"https://" + value;
    return PercentEncodeUrlSpaces(value);
}

} // namespace AddressBar
