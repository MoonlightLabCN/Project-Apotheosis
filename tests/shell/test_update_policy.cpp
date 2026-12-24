#include "UpdatePolicy.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Check(bool condition, const std::string& message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

std::string ReadFixture(const std::string& directory, const std::string& name)
{
    std::ifstream input(directory + "/" + name, std::ios::binary);
    if (!input) {
        Check(false, "missing fixture " + name);
        return {};
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

void CheckFixture(const std::string& directory, const std::string& name, bool valid, bool newer)
{
    UpdatePolicy::LatestRelease release;
    const bool accepted = UpdatePolicy::ParseLatestRelease(ReadFixture(directory, name), release);
    Check(accepted == valid, name + " acceptance");
    if (!valid)
        return;
    UpdatePolicy::Version current;
    Check(UpdatePolicy::ParseStableReleaseTag("v0.9.0.20", current), "current version parses");
    Check(UpdatePolicy::IsNewer(release.version, current) == newer, name + " comparison");
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "usage: test-update-policy <fixture-directory>\n";
        return 2;
    }
    const std::string directory = argv[1];
    Check(std::string(UpdatePolicy::LatestReleasesUrl)
        == "https://api.github.com/repos/MoonlightLabCN/Project-Apotheosis/releases/latest",
        "canonical latest-release endpoint");
    Check(std::string(UpdatePolicy::ReleasesPageUrl)
        == "https://github.com/MoonlightLabCN/Project-Apotheosis/releases/latest",
        "canonical stable release page");

    CheckFixture(directory, "newer.json", true, true);
    CheckFixture(directory, "older.json", true, false);
    CheckFixture(directory, "equal.json", true, false);
    CheckFixture(directory, "preview.json", false, false);
    CheckFixture(directory, "beta.json", false, false);
    CheckFixture(directory, "prerelease.json", false, false);
    CheckFixture(directory, "missing-prerelease.json", false, false);
    CheckFixture(directory, "malformed.json", false, false);

    UpdatePolicy::LatestRelease unicodeRelease;
    Check(UpdatePolicy::ParseLatestRelease(
        R"({"tag_name":"v0.9.0.21","prerelease":false,"draft":false,"html_url":"https://github.com/MoonlightLabCN/Project-Apotheosis/releases/tag/v0.9.0.21","body":"caf\u00e9 \ud83d\ude80"})",
        unicodeRelease), "escaped Unicode in unknown fields is valid JSON");

    const std::vector<std::string> invalidTags = {
        "", "v", "0.9.0.21", "V0.9.0.21", "v0.9.0", "v0.9.0.21.1",
        "v0.9.0.21-beta", "v0.9.0.21 ", " v0.9.0.21", "v00.9.0.21",
        "v0.9.0.65536", "v0.9.0.4294967297", "v0.9.0.999999999999999999999999",
        "v0.9.0.-1", "preview-0.9.0.21"
    };
    for (const auto& tag : invalidTags) {
        UpdatePolicy::Version version;
        Check(!UpdatePolicy::ParseStableReleaseTag(tag, version), "reject tag: " + tag);
    }

    UpdatePolicy::Version maximum;
    Check(UpdatePolicy::ParseStableReleaseTag("v65535.0.1.0", maximum), "UWP component maximum");
    Check(!UpdatePolicy::IsNewer(maximum, maximum), "equal versions are not newer");

    if (failures)
        return 1;
    std::cout << "update policy fixture and tag cases passed\n";
    return 0;
}
