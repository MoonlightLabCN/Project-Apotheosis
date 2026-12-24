#include "MediaAudioGeneration.h"
#include "MediaAudioStartupState.h"

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

// Portable model of the three asynchronous startup stages. It uses the same
// generation/startup primitives as MediaAudio and records whether a stale stage
// was allowed to create or start anything.
class PendingAudioStartup {
public:
    void begin()
    {
        token = m_generation.begin();
        endpointToken = token;
        m_startup.beginCreation();
        started = false;
    }

    void reset()
    {
        m_generation.invalidate();
        m_startup.reset();
        started = false;
        // Keep request flags: an already-issued async operation can still complete
        // after Reset and its late graph must be recognised and disposed.
    }

    void completeEndpointProbe()
    {
        if (m_generation.isCurrent(endpointToken)) {
            graphToken = endpointToken;
            graphRequested = true;
        }
    }

    void completeGraphCreation()
    {
        if (!m_generation.isCurrent(graphToken)) {
            if (graphRequested)
                lateGraphStopped = true;
            return;
        }
        if (graphRequested) {
            outputToken = graphToken;
            outputRequested = true;
        }
    }

    void completeOutputNodeCreation()
    {
        if (!m_generation.isCurrent(outputToken) || !outputRequested)
            return;
        m_startup.markOutputReady();
        m_startup.markConnected();
        if (m_startup.canStart() && m_startup.markStarted())
            started = true;
    }

    Harness::MediaAudioGeneration::Token token { 0 };
    Harness::MediaAudioGeneration::Token endpointToken { 0 };
    Harness::MediaAudioGeneration::Token graphToken { 0 };
    Harness::MediaAudioGeneration::Token outputToken { 0 };
    bool graphRequested { false };
    bool outputRequested { false };
    bool lateGraphStopped { false };
    bool started { false };

private:
    Harness::MediaAudioGeneration m_generation;
    Harness::MediaAudioStartupState m_startup;
};

bool stopDuringEndpointProbe()
{
    PendingAudioStartup startup;
    startup.begin();
    startup.reset();
    startup.completeEndpointProbe();
    return require(!startup.graphRequested, "stale endpoint probe must not request a graph")
        && require(!startup.started, "stale endpoint probe must not start audio");
}

bool stopDuringGraphCreation()
{
    PendingAudioStartup startup;
    startup.begin();
    startup.completeEndpointProbe();
    startup.reset();
    startup.completeGraphCreation();
    startup.completeOutputNodeCreation();
    return require(startup.lateGraphStopped, "late graph must be stopped after Reset")
        && require(!startup.outputRequested, "stale graph must not request an output node")
        && require(!startup.started, "stale graph must not start audio");
}

bool stopDuringOutputNodeCreation()
{
    PendingAudioStartup startup;
    startup.begin();
    startup.completeEndpointProbe();
    startup.completeGraphCreation();
    startup.reset();
    startup.completeOutputNodeCreation();
    return require(!startup.started, "stale output node must not start audio");
}

bool formatChangeDuringEachStage()
{
    bool ok = true;
    for (int stage = 0; stage < 3; ++stage) {
        PendingAudioStartup startup;
        startup.begin();
        if (stage >= 1)
            startup.completeEndpointProbe();
        if (stage >= 2)
            startup.completeGraphCreation();

        startup.reset(); // Format rebuild invalidates the old generation.
        startup.begin();
        const auto currentToken = startup.token;

        if (stage == 0)
            startup.completeEndpointProbe();
        else if (stage == 1)
            startup.completeGraphCreation();
        else
            startup.completeOutputNodeCreation();

        ok &= require(startup.token == currentToken, "old completion must not replace current token");
        ok &= require(!startup.started, "old completion must not start replacement audio");

        startup.completeEndpointProbe();
        startup.completeGraphCreation();
        startup.completeOutputNodeCreation();
        ok &= require(startup.started, "current generation must still start normally");
    }
    return ok;
}

bool invalidTokenNeverMatches()
{
    Harness::MediaAudioGeneration generation;
    return require(!generation.isCurrent(0), "zero token must never be current")
        && require(generation.begin() != 0, "issued token must be nonzero");
}

} // namespace

int main()
{
    bool ok = true;
    ok &= stopDuringEndpointProbe();
    ok &= stopDuringGraphCreation();
    ok &= stopDuringOutputNodeCreation();
    ok &= formatChangeDuringEachStage();
    ok &= invalidTokenNeverMatches();
    if (!ok)
        return 1;
    std::cout << "AudioGraph generation cancellation tests passed\n";
    return 0;
}
