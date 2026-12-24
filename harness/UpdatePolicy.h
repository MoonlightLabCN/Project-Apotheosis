#pragma once

#include <cstddef>
#include <string>

namespace UpdatePolicy {

// GitHub's latest-release endpoint excludes drafts and prereleases. Keep the
// repository identity here so the installed app and host tests cannot drift.
static constexpr const char* LatestReleasesUrl =
    "https://api.github.com/repos/MoonlightLabCN/Project-Apotheosis/releases/latest";
static constexpr const char* ReleasesPageUrl =
    "https://github.com/MoonlightLabCN/Project-Apotheosis/releases/latest";

struct Version {
    unsigned int parts[4] { 0, 0, 0, 0 };
};

struct LatestRelease {
    Version version;
    std::string tag;
    std::string htmlUrl;
};

inline bool ParseStableReleaseTag(const std::string& tag, Version& version)
{
    // Stable tags are exactly v<major>.<minor>.<build>.<revision>. Preview
    // names, beta suffixes, missing components, whitespace and overflow are
    // rejected rather than silently truncated into a comparable version.
    if (tag.size() < 8 || tag[0] != 'v')
        return false;
    size_t position = 1;
    for (unsigned int part = 0; part < 4; ++part) {
        const size_t start = position;
        unsigned int value = 0;
        while (position < tag.size() && tag[position] >= '0' && tag[position] <= '9') {
            const unsigned int digit = static_cast<unsigned int>(tag[position] - '0');
            if (value > (65535 - digit) / 10)
                return false;
            value = value * 10 + digit;
            ++position;
        }
        if (position == start || (position - start > 1 && tag[start] == '0'))
            return false;
        version.parts[part] = value;
        if (part != 3) {
            if (position >= tag.size() || tag[position] != '.')
                return false;
            ++position;
        }
    }
    return position == tag.size();
}

inline bool IsNewer(const Version& candidate, const Version& current)
{
    for (unsigned int part = 0; part < 4; ++part) {
        if (candidate.parts[part] != current.parts[part])
            return candidate.parts[part] > current.parts[part];
    }
    return false;
}

namespace Detail {

// Minimal bounded JSON reader for the flat fields needed from GitHub's release
// object. Unknown values are skipped structurally, so a body/asset string that
// merely contains "tag_name" or "prerelease" cannot satisfy a top-level field.
class JsonReader {
public:
    explicit JsonReader(const std::string& input) : text(input) {}

    bool ParseRelease(LatestRelease& release, bool& prerelease, bool& hasHtmlUrl)
    {
        if (text.size() > 1024 * 1024)
            return false;
        prerelease = true;
        hasHtmlUrl = false;
        bool hasTag = false;
        bool hasPrerelease = false;
        bool hasDraft = false;
        bool draft = false;
        SkipWhitespace();
        if (!Consume('{'))
            return false;
        SkipWhitespace();
        if (Consume('}')) {
            SkipWhitespace();
            return false;
        }
        for (;;) {
            std::string key;
            if (!ParseString(key))
                return false;
            SkipWhitespace();
            if (!Consume(':'))
                return false;
            SkipWhitespace();
            if (key == "tag_name") {
                if (hasTag || !ParseString(release.tag))
                    return false;
                hasTag = true;
            } else if (key == "html_url") {
                if (hasHtmlUrl || !ParseString(release.htmlUrl))
                    return false;
                hasHtmlUrl = true;
            } else if (key == "prerelease") {
                if (hasPrerelease || !ParseBool(prerelease))
                    return false;
                hasPrerelease = true;
            } else if (key == "draft") {
                if (hasDraft || !ParseBool(draft))
                    return false;
                hasDraft = true;
            } else if (!SkipValue(0)) {
                return false;
            }
            SkipWhitespace();
            if (Consume('}'))
                break;
            if (!Consume(','))
                return false;
            SkipWhitespace();
        }
        SkipWhitespace();
        return position == text.size() && hasTag && hasPrerelease && !prerelease
            && (!hasDraft || !draft) && ParseStableReleaseTag(release.tag, release.version);
    }

private:
    const std::string& text;
    size_t position { 0 };

    void SkipWhitespace()
    {
        while (position < text.size() && (text[position] == ' ' || text[position] == '\t'
            || text[position] == '\r' || text[position] == '\n'))
            ++position;
    }

    bool Consume(char expected)
    {
        if (position >= text.size() || text[position] != expected)
            return false;
        ++position;
        return true;
    }

    bool ParseBool(bool& value)
    {
        if (text.compare(position, 4, "true") == 0) {
            position += 4;
            value = true;
            return true;
        }
        if (text.compare(position, 5, "false") == 0) {
            position += 5;
            value = false;
            return true;
        }
        return false;
    }

    bool ConsumeLiteral(const char* literal, size_t length)
    {
        if (text.compare(position, length, literal) != 0)
            return false;
        position += length;
        return true;
    }

    static bool IsHex(char c)
    {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }

    static void AppendUtf8(std::string& value, unsigned int codePoint)
    {
        if (codePoint <= 0x7f) {
            value.push_back(static_cast<char>(codePoint));
        } else if (codePoint <= 0x7ff) {
            value.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
            value.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
        } else if (codePoint <= 0xffff) {
            value.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
            value.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
            value.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
        } else {
            value.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
            value.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
            value.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
            value.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
        }
    }

    bool ParseString(std::string& value)
    {
        if (!Consume('"'))
            return false;
        value.clear();
        while (position < text.size()) {
            const unsigned char c = static_cast<unsigned char>(text[position++]);
            if (c == '"')
                return true;
            if (c < 0x20)
                return false;
            if (c != '\\') {
                value.push_back(static_cast<char>(c));
                continue;
            }
            if (position >= text.size())
                return false;
            const char escaped = text[position++];
            switch (escaped) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case '/': value.push_back('/'); break;
            case 'b': value.push_back('\b'); break;
            case 'f': value.push_back('\f'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            case 'u': {
                if (position + 4 > text.size())
                    return false;
                unsigned int codePoint = 0;
                for (unsigned int i = 0; i < 4; ++i) {
                    const char hex = text[position++];
                    if (!IsHex(hex))
                        return false;
                    codePoint = codePoint * 16 + static_cast<unsigned int>(
                        hex <= '9' ? hex - '0' : (hex <= 'F' ? hex - 'A' + 10 : hex - 'a' + 10));
                }
                if (codePoint >= 0xd800 && codePoint <= 0xdbff) {
                    if (position + 6 > text.size() || text[position] != '\\' || text[position + 1] != 'u')
                        return false;
                    position += 2;
                    unsigned int low = 0;
                    for (unsigned int i = 0; i < 4; ++i) {
                        const char hex = text[position++];
                        if (!IsHex(hex))
                            return false;
                        low = low * 16 + static_cast<unsigned int>(
                            hex <= '9' ? hex - '0' : (hex <= 'F' ? hex - 'A' + 10 : hex - 'a' + 10));
                    }
                    if (low < 0xdc00 || low > 0xdfff)
                        return false;
                    codePoint = 0x10000 + ((codePoint - 0xd800) << 10) + (low - 0xdc00);
                } else if (codePoint >= 0xdc00 && codePoint <= 0xdfff) {
                    return false;
                }
                AppendUtf8(value, codePoint);
                break;
            }
            default:
                return false;
            }
        }
        return false;
    }

    bool SkipValue(unsigned int depth)
    {
        if (depth > 32 || position >= text.size())
            return false;
        const char c = text[position];
        if (c == '"') {
            std::string ignored;
            return ParseString(ignored);
        }
        if (c == '{' || c == '[') {
            const bool object = c == '{';
            const char close = object ? '}' : ']';
            ++position;
            SkipWhitespace();
            if (Consume(close))
                return true;
            for (;;) {
                if (object) {
                    std::string ignoredKey;
                    if (!ParseString(ignoredKey))
                        return false;
                    SkipWhitespace();
                    if (!Consume(':'))
                        return false;
                    SkipWhitespace();
                }
                if (!SkipValue(depth + 1))
                    return false;
                SkipWhitespace();
                if (Consume(close))
                    return true;
                if (!Consume(','))
                    return false;
                SkipWhitespace();
            }
        }
        if (ConsumeLiteral("true", 4) || ConsumeLiteral("false", 5) || ConsumeLiteral("null", 4))
            return true;
        const size_t start = position;
        if (text[position] == '-')
            ++position;
        while (position < text.size() && ((text[position] >= '0' && text[position] <= '9')
            || text[position] == '.' || text[position] == 'e' || text[position] == 'E'
            || text[position] == '+' || text[position] == '-'))
            ++position;
        return position > start;
    }
};

} // namespace Detail

inline bool ParseLatestRelease(const std::string& json, LatestRelease& release)
{
    bool prerelease = true;
    bool hasHtmlUrl = false;
    return Detail::JsonReader(json).ParseRelease(release, prerelease, hasHtmlUrl);
}

} // namespace UpdatePolicy
