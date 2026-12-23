#pragma once

#include <string>
#include <string_view>

namespace NavigationSecurity {

enum class State {
    Neutral,
    Pending,
    Secure,
    Insecure,
    Failed,
};

inline State Classify(std::wstring_view url, bool loading, bool loadOk)
{
    std::wstring lower(url);
    for (wchar_t& c : lower) {
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    if (lower.empty() || lower == L"about:home" || lower.rfind(L"about:", 0) == 0)
        return State::Neutral;
    if (lower.rfind(L"https://", 0) == 0) {
        if (loading)
            return State::Pending;
        return loadOk ? State::Secure : State::Failed;
    }
    if (lower.rfind(L"http://", 0) == 0)
        return State::Insecure;
    return State::Neutral;
}

} // namespace NavigationSecurity
