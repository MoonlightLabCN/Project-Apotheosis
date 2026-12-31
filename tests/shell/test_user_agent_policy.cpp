#include "UserAgentPolicy.h"

#include <iostream>
#include <string>

namespace {

int failures = 0;

void Check(bool condition, const std::string& message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

} // namespace

int main()
{
    using UserAgentPolicy::DesktopUserAgent;
    using UserAgentPolicy::MobileUserAgent;

    Check(std::string(UserAgentPolicy::Resolve(nullptr, true)) == MobileUserAgent,
        "null custom falls back to mobile");
    Check(std::string(UserAgentPolicy::Resolve("", true)) == MobileUserAgent,
        "empty custom falls back to mobile");
    Check(std::string(UserAgentPolicy::Resolve("", false)) == DesktopUserAgent,
        "empty custom falls back to desktop");
    Check(std::string(UserAgentPolicy::Resolve("Custom/1.0", true)) == "Custom/1.0",
        "custom overrides mobile");
    Check(std::string(UserAgentPolicy::Resolve("Custom/1.0", false)) == "Custom/1.0",
        "custom overrides desktop");
    const std::string custom = "Custom/2.0";
    Check(std::string(UserAgentPolicy::Resolve(custom.c_str(), false)) == "Custom/2.0",
        "owned custom string resolves without changing mode");

    UserAgentPolicy::State state;
    state.custom = "Custom/3.0";
    Check(std::string(UserAgentPolicy::Resolve(state.custom.c_str(), state.mobile)) == "Custom/3.0",
        "configured custom mode starts active");
    const std::string before = UserAgentPolicy::Resolve(state.custom.c_str(), state.mobile);
    state = UserAgentPolicy::Toggle(state);
    Check(!state.mobile && state.custom.empty(), "first toggle selects desktop and clears custom");
    const std::string after = UserAgentPolicy::Resolve(state.custom.c_str(), state.mobile);
    Check(after == DesktopUserAgent && after != before, "first toggle changes effective UA");
    Check(!state.mobile, "persisted desktop mode survives toggle round trip");

    state = UserAgentPolicy::Toggle(state);
    Check(state.mobile && state.custom.empty(), "second toggle returns to mobile");
    Check(std::string(UserAgentPolicy::Resolve(state.custom.c_str(), state.mobile)) == MobileUserAgent,
        "second toggle resolves mobile UA");

    state.custom = "Custom/4.0";
    state = UserAgentPolicy::Toggle(state);
    Check(!state.mobile && state.custom.empty()
        && std::string(UserAgentPolicy::Resolve(state.custom.c_str(), state.mobile)) == DesktopUserAgent,
        "toggle from custom desktop mode still leaves custom mode");

    if (failures)
        return 1;
    std::cout << "user-agent precedence and toggle cases passed\n";
    return 0;
}
