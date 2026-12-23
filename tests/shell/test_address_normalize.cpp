#include "AddressBarModel.h"

#include <iostream>
#include <string>
#include <vector>

using AddressBar::Normalize;

int main()
{
    const std::wstring prefix = L"https://search.example/?q=";
    struct Case {
        const wchar_t* input;
        const wchar_t* expected;
    };
    const std::vector<Case> cases = {
        { L"", L"about:home" },
        { L" \t ", L"about:home" },
        { L"about:blank", L"about:blank" },
        { L"ABOUT:home", L"ABOUT:home" },
        { L"example.com", L"https://example.com" },
        { L"localhost", L"https://localhost" },
        { L"localhost:8080/path", L"https://localhost:8080/path" },
        { L"127.0.0.1:8080", L"https://127.0.0.1:8080" },
        { L"[::1]:8080", L"https://[::1]:8080" },
        { L"https://example.com/a b?x=1&y=2", L"https://example.com/a%20b?x=1&y=2" },
        { L"C++", L"https://search.example/?q=C%2B%2B" },
        { L"a&b=c", L"https://search.example/?q=a%26b%3Dc" },
        { L"hello world", L"https://search.example/?q=hello%20world" },
        { L"caf\x00e9", L"https://search.example/?q=caf%C3%A9" },
        { L"\x4f60\x597d", L"https://search.example/?q=%E4%BD%A0%E5%A5%BD" },
    };

    int failures = 0;
    for (const auto& test : cases) {
        const std::wstring actual = Normalize(test.input, prefix);
        if (actual != test.expected) {
            std::wcerr << L"Normalize failed for input #" << (&test - cases.data()) + 1
                       << L": got " << actual << L", expected " << test.expected << L'\n';
            ++failures;
        }
    }
    if (failures)
        return 1;
    std::cout << "address normalization cases passed\n";
    return 0;
}
