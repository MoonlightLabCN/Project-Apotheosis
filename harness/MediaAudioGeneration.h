#pragma once

#include <atomic>
#include <cstdint>

namespace Harness {

// Every asynchronous AudioGraph startup step captures a token. Reset/Stop/format
// rebuild invalidates the token, so a late continuation can dispose its result but
// can never touch or start the replacement graph. Atomic because PPL continuations
// may complete off the UI thread.
class MediaAudioGeneration {
public:
    using Token = std::uint64_t;

    Token begin() { return advance(); }
    void invalidate() { advance(); }

    bool isCurrent(Token token) const
    {
        return token != 0 && token == m_value.load(std::memory_order_acquire);
    }

private:
    static Token next(Token value)
    {
        ++value;
        return value == 0 ? 1 : value;
    }

    Token advance()
    {
        return next(m_value.fetch_add(1, std::memory_order_acq_rel));
    }

    std::atomic<Token> m_value { 0 };
};

} // namespace Harness
