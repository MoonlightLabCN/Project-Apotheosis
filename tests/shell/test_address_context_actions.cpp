#include "AddressContextActions.h"

#include <iostream>
#include <string>

int main()
{
    const struct {
        const wchar_t* input;
        const wchar_t* expected;
    } cases[] = {
        { L"https://example.com/path", L"https://example.com/path" },
        { L"  https://example.com/path\r\n", L"https://example.com/path" },
        { L"\t\n ", L"" },
        { L"", L"" },
        { L"C++", L"C++" },
        { L"https://example.com/a b", L"https://example.com/a b" },
        { L"https://example.com/\u4e2d\u6587", L"https://example.com/\u4e2d\u6587" },
    };

    for (const auto& c : cases) {
        const auto actual = AddressContextActions::TrimClipboardAddress(c.input);
        if (actual != c.expected) {
            std::wcerr << L"unexpected trimmed clipboard address\n";
            return 1;
        }
    }
    std::cout << "address context action tests passed\n";
}
