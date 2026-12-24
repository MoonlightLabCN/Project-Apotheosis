#pragma once

#include <string>

namespace UserAgentPolicy {

static constexpr const char* MobileUserAgent =
    "Mozilla/5.0 (iPhone; CPU iPhone OS 16_4 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/16.4 Mobile/15E148 Safari/604.1";
static constexpr const char* DesktopUserAgent =
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36 Edg/120.0.0.0";

struct State {
    bool mobile { true };
    std::string custom;
};

// A non-empty custom value is an explicit override for either built-in mode.
// The returned pointer is owned by the custom buffer or static string storage.
inline const char* Resolve(const char* custom, bool mobile)
{
    if (custom && *custom)
        return custom;
    return mobile ? MobileUserAgent : DesktopUserAgent;
}

inline const char* Resolve(const std::string& custom, bool mobile)
{
    return Resolve(custom.c_str(), mobile);
}

// The shell's mode button is a mobile/desktop choice, not a custom-UA choice.
// Toggling it must leave custom mode so the new effective UA really changes.
inline State Toggle(State state)
{
    state.mobile = !state.mobile;
    state.custom.clear();
    return state;
}

} // namespace UserAgentPolicy
