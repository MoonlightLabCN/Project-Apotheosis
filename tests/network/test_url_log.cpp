#include "UrlLog.h"

#include <iostream>
#include <string>
#include <vector>

struct Case {
    const char* input;
    const char* expected;
};

int main()
{
    const std::vector<Case> cases = {
        { "", "" },
        { "https://example.com/path?token=secret#frag", "example.com" },
        { "https://user:pass@example.com:8443/path", "example.com:8443" },
        { "http://[::1]:8080/a?x=1", "[::1]:8080" },
        { "example.com/path?x=1", "example.com" },
        { "https://example.com", "example.com" },
        { "https://user@example.com?x=1", "example.com" },
        { "https://", "" },
    };
    for (const auto& test : cases) {
        const std::string actual = Apotheosis::UrlHostForLog(test.input);
        if (actual != test.expected) {
            std::cerr << "UrlHostForLog failed: expected '" << test.expected
                      << "', got '" << actual << "'\n";
            return 1;
        }
    }
    std::cout << "URL log redaction cases passed\n";
    return 0;
}
