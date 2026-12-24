#pragma once

#include <string>

namespace Apotheosis {

// Keep only the URL authority for diagnostics. Userinfo, query strings, and
// fragments must never reach stage/memory/performance logs.
inline std::string UrlHostForLog(const std::string& url)
{
    size_t scheme = url.find("://");
    size_t start = scheme == std::string::npos ? 0 : scheme + 3;
    size_t end = url.find_first_of("/?#", start);
    if (end == std::string::npos)
        end = url.size();
    std::string authority = url.substr(start, end - start);
    size_t at = authority.rfind('@');
    if (at != std::string::npos)
        authority.erase(0, at + 1);
    return authority;
}

}
