#pragma once

#include <string>

namespace AddressBar {

inline bool IsAsciiSpace(wchar_t c)
{
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
}

inline std::wstring Trim(const std::wstring& value)
{
    size_t first = 0;
    while (first < value.size() && IsAsciiSpace(value[first]))
        ++first;
    size_t last = value.size();
    while (last > first && IsAsciiSpace(value[last - 1]))
        --last;
    return value.substr(first, last - first);
}

inline std::wstring LowerAscii(const std::wstring& value)
{
    std::wstring result(value);
    for (wchar_t& c : result) {
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return result;
}

inline bool StartsWith(const std::wstring& value, const std::wstring& prefix)
{
    return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

inline bool IsLocalhost(const std::wstring& value)
{
    const std::wstring lower = LowerAscii(value);
    if (!StartsWith(lower, L"localhost"))
        return false;
    return lower.size() == 9 || lower[9] == L':' || lower[9] == L'/' || lower[9] == L'?' || lower[9] == L'#';
}

inline bool IsIpv6Literal(const std::wstring& value)
{
    return value.size() >= 2 && value.front() == L'[' && value.find(L']') != std::wstring::npos;
}

inline bool LooksLikeUrl(const std::wstring& value)
{
    if (value.find(L"://") != std::wstring::npos || IsLocalhost(value) || IsIpv6Literal(value))
        return true;
    if (value.find_first_of(L" \t\r\n") != std::wstring::npos)
        return false;
    return value.find(L'.') != std::wstring::npos;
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

inline std::string PercentEncodeQuery(const std::wstring& value)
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

inline std::wstring PercentEncodeUrlSpaces(const std::wstring& value)
{
    std::wstring encoded;
    encoded.reserve(value.size());
    for (wchar_t c : value) {
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n')
            encoded += L"%20";
        else
            encoded.push_back(c);
    }
    return encoded;
}

inline std::wstring Normalize(const std::wstring& raw, const std::wstring& searchPrefix)
{
    std::wstring value = Trim(raw);
    if (value.empty())
        return L"about:home";

    const std::wstring lower = LowerAscii(value);
    if (StartsWith(lower, L"about:"))
        return value;

    if (!LooksLikeUrl(value)) {
        const std::string query = PercentEncodeQuery(value);
        return searchPrefix + std::wstring(query.begin(), query.end());
    }

    if (value.find(L"://") == std::wstring::npos)
        value = L"https://" + value;
    return PercentEncodeUrlSpaces(value);
}

} // namespace AddressBar
