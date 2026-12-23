#pragma once

#include <string>

namespace NavigationSecurity {

inline std::wstring LowerAscii(const std::wstring& value)
{
    std::wstring result(value);
    for (wchar_t& c : result) {
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    return result;
}

inline std::wstring Scheme(const std::wstring& raw)
{
    const std::wstring value = LowerAscii(raw);
    const size_t colon = value.find(L':');
    if (colon == std::wstring::npos || colon == 0)
        return std::wstring();
    return value.substr(0, colon);
}

enum class State { Pending, Secure, Insecure, Failed };

inline State Classify(const std::wstring& raw, bool navigationFailed)
{
    if (navigationFailed)
        return State::Failed;
    const std::wstring urlScheme = Scheme(raw);
    if (urlScheme == L"https")
        return State::Secure;
    return State::Insecure;
}

inline const wchar_t* Label(State state)
{
    switch (state) {
    case State::Pending:
        return L"Navigation pending";
    case State::Secure:
        return L"Secure connection";
    case State::Insecure:
        return L"Insecure connection";
    case State::Failed:
        return L"Navigation failed";
    }
    return L"Navigation pending";
}

} // namespace NavigationSecurity
