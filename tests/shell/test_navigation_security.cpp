#include "NavigationSecurity.h"

#include <iostream>
#include <string_view>

using NavigationSecurity::State;

int main()
{
    struct Case {
        std::wstring_view url;
        bool loading;
        bool loadOk;
        State expected;
    };
    const Case cases[] = {
        { L"about:home", false, true, State::Neutral },
        { L"about:blank", false, true, State::Neutral },
        { L"https://example.com", false, true, State::Secure },
        { L"https://example.com", true, false, State::Pending },
        { L"https://example.com", false, false, State::Failed },
        { L"HTTPS://example.com", false, true, State::Secure },
        { L"HTTPS://example.com", false, false, State::Failed },
        { L"http://example.com", false, true, State::Insecure },
        { L"http://example.com", false, false, State::Insecure },
        { L"file:///local.html", false, true, State::Neutral },
    };

    for (const auto& test : cases) {
        const State actual = NavigationSecurity::Classify(test.url, test.loading, test.loadOk);
        if (actual != test.expected) {
            std::wcerr << L"navigation security classification failed\n";
            return 1;
        }
    }
    std::cout << "navigation security cases passed\n";
    return 0;
}
