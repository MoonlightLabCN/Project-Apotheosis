#pragma once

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
    if (url.empty() || url == L"about:home" || url.rfind(L"about:", 0) == 0)
        return State::Neutral;
    if (url.rfind(L"https://", 0) == 0) {
        if (loading)
            return State::Pending;
        return loadOk ? State::Secure : State::Failed;
    }
    if (url.rfind(L"http://", 0) == 0)
        return State::Insecure;
    return State::Neutral;
}

} // namespace NavigationSecurity
