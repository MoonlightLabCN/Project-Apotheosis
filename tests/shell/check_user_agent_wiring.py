#!/usr/bin/env python3
"""Structural guards for shell/engine User-Agent precedence and persistence."""

from pathlib import Path

root = Path(__file__).resolve().parents[2]
main = (root / "harness/MainPage.xaml.cpp").read_text(encoding="utf-8")
header = (root / "harness/MainPage.xaml.h").read_text(encoding="utf-8")
project = (root / "harness/Harness.vcxproj").read_text(encoding="utf-8")
driver = (root / "port/WebCoreDriver.cpp").read_text(encoding="utf-8")
loader = (root / "port/LoadingFrameLoaderClient.cpp").read_text(encoding="utf-8")
policy = (root / "port/UserAgentPolicy.h").read_text(encoding="utf-8")
workflow = (root / ".github/workflows/ci.yml").read_text(encoding="utf-8")


def function_body(source, name):
    start = source.find(f"void MainPage::{name}()")
    if start < 0:
        return ""
    opening = source.find("{", start)
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening:index + 1]
    return ""


toggle = function_body(main, "DoToggleUA")
apply_ua = function_body(main, "ApplyUserAgentSetting")
apply_settings = function_body(main, "ApplySettings")
hide_settings = function_body(main, "HideSettings")
save_settings = function_body(main, "SaveSettings")

checks = {
    "shell includes shared UA policy": '#include "../port/UserAgentPolicy.h"' in main,
    "project lists shared UA policy": '<ClInclude Include="..\\port\\UserAgentPolicy.h" />' in project,
    "toggle uses tested state transition": "UserAgentPolicy::Toggle(state)" in toggle,
    "toggle persists selected desktop mode": "m_setUaDesktop = !m_uaMobile" in toggle,
    "toggle clears custom setting": "m_uaCustom = Utf8ToWide(state.custom)" in toggle
        and 'SetUaCustomBox->Text = ref new String(L"")' in toggle,
    "toggle saves before reload": toggle.index("SaveSettings()") < toggle.index("NavigateTo("),
    "engine receives both mode and custom override": "WebCoreSetUserAgentMobile(mobile)" in apply_ua
        and "WebCoreSetUserAgentString(ua.empty() ? nullptr : ua.c_str())" in apply_ua,
    "settings apply derives mode and shared setter": "m_uaMobile = !m_setUaDesktop" in apply_settings
        and "ApplyUserAgentSetting()" in apply_settings,
    "settings switch also exits custom mode": "uaModeChanged" in hide_settings
        and "m_uaCustom.clear()" in hide_settings,
    "persistence writes mode and custom value": '"ua=" + std::to_string(m_setUaDesktop ? 1 : 0)' in save_settings
        and '"ua_custom=" + WideToUtf8(m_uaCustom)' in save_settings,
    "policy helper declared in page": "void ApplyUserAgentSetting();" in header,
    "downloads use shared resolver": "UserAgentPolicy::Resolve(g_apoCustomUA, g_apoUaMobile)" in driver,
    "page loads use shared resolver": "UserAgentPolicy::Resolve(g_apoCustomUA, g_apoUaMobile)" in loader,
    "UA strings centralized": "CPU iPhone OS 16_4" not in driver + loader
        and "CPU iPhone OS 16_4" in policy and "Edg/120.0.0.0" in policy,
    "CI runs host policy tests": "tests/shell/test_user_agent_policy.cpp" in workflow
        and "check_user_agent_wiring.py" in workflow,
}

failed = [name for name, passed in checks.items() if not passed]
for name in failed:
    print(f"FAIL: {name}")
if failed:
    raise SystemExit(1)
print("user-agent wiring passed")
