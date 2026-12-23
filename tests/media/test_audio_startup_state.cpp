#include "MediaAudioStartupState.h"

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool successfulStartup()
{
    Harness::MediaAudioStartupState state;
    bool ok = true;
    ok &= require(!state.canStart(), "idle state must not start");
    ok &= require(!state.markStarted(), "idle state must reject Started");
    ok &= require(state.beginCreation(), "creation begins from Idle");
    ok &= require(!state.canStart(), "creation alone must not start");
    ok &= require(state.markOutputReady(), "output becomes ready");
    ok &= require(!state.canStart(), "output without connection must not start");
    ok &= require(state.markConnected(), "connection becomes ready");
    ok &= require(state.canStart(), "connected graph may start");
    ok &= require(state.markStarted(), "connected graph starts once");
    ok &= require(state.isStarted(), "started state is visible");
    ok &= require(!state.markStarted(), "graph cannot start twice");
    return ok;
}

bool connectionFailureIsRetryable()
{
    Harness::MediaAudioStartupState state;
    bool ok = true;
    state.beginCreation();
    state.markOutputReady();
    state.failStartup(); // AddOutgoingConnection threw.
    ok &= require(state.isRetryable(), "connection failure remains retryable");
    ok &= require(!state.canStart(), "failed connection must not start");
    ok &= require(!state.markStarted(), "failed connection rejects Started");
    ok &= require(state.beginCreation(), "retry begins from Retryable");
    state.markOutputReady();
    state.markConnected();
    ok &= require(state.markStarted(), "retry can start after a real connection");
    return ok;
}

bool invalidTransitionsCannotStart()
{
    Harness::MediaAudioStartupState state;
    bool ok = true;
    state.beginCreation();
    ok &= require(!state.markConnected(), "connection requires an output node");
    ok &= require(!state.canStart(), "missing output/connection must not start");
    ok &= require(!state.beginCreation(), "duplicate creation is rejected");
    state.markOutputReady();
    ok &= require(!state.markOutputReady(), "duplicate output is rejected");
    state.reset();
    ok &= require(state.phase() == Harness::MediaAudioStartupPhase::Idle, "reset returns to Idle");
    ok &= require(!state.canStart(), "reset state must not start");
    return ok;
}

} // namespace

int main()
{
    bool ok = true;
    ok &= successfulStartup();
    ok &= connectionFailureIsRetryable();
    ok &= invalidTransitionsCannotStart();
    if (!ok)
        return 1;
    std::cout << "AudioGraph startup state tests passed\n";
    return 0;
}
