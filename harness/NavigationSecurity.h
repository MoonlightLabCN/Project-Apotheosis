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

enum class State { Neutral, Pending, Secure, Insecure, Failed };

inline State Classify(const std::wstring& raw, bool loading, bool loadOk)
{
    const std::wstring lower = LowerAscii(raw);
    if (lower.empty() || lower == L"about:home" || lower.compare(0, 6, L"about:") == 0)
        return State::Neutral;
    if (lower.compare(0, 8, L"https://") == 0) {
        if (loading)
            return State::Pending;
        return loadOk ? State::Secure : State::Failed;
    }
    if (lower.compare(0, 7, L"http://") == 0)
        return State::Insecure;
    return State::Neutral;
}

inline const wchar_t* Label(State state)
{
    switch (state) {
    case State::Neutral:
        return L"Internal page";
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
