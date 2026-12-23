#pragma once

namespace Harness {

// Portable state machine for AudioGraph startup. Kept independent of WinRT so the
// "never Start an unconnected graph" rule can be regression-tested on the host.
enum class MediaAudioStartupPhase {
    Idle,
    Creating,
    OutputReady,
    ReadyToStart,
    Started,
    Retryable,
};

class MediaAudioStartupState {
public:
    bool beginCreation()
    {
        if (isCreating() || m_phase == MediaAudioStartupPhase::Started)
            return false;
        m_phase = MediaAudioStartupPhase::Creating;
        return true;
    }

    bool markOutputReady()
    {
        if (m_phase != MediaAudioStartupPhase::Creating)
            return false;
        m_phase = MediaAudioStartupPhase::OutputReady;
        return true;
    }

    bool markConnected()
    {
        if (m_phase != MediaAudioStartupPhase::OutputReady)
            return false;
        m_phase = MediaAudioStartupPhase::ReadyToStart;
        return true;
    }

    bool canStart() const { return m_phase == MediaAudioStartupPhase::ReadyToStart; }

    bool markStarted()
    {
        if (!canStart())
            return false;
        m_phase = MediaAudioStartupPhase::Started;
        return true;
    }

    void failStartup()
    {
        if (m_phase != MediaAudioStartupPhase::Started)
            m_phase = MediaAudioStartupPhase::Retryable;
    }

    void reset() { m_phase = MediaAudioStartupPhase::Idle; }

    bool isCreating() const
    {
        return m_phase == MediaAudioStartupPhase::Creating
            || m_phase == MediaAudioStartupPhase::OutputReady
            || m_phase == MediaAudioStartupPhase::ReadyToStart;
    }

    bool isStarted() const { return m_phase == MediaAudioStartupPhase::Started; }
    bool isRetryable() const { return m_phase == MediaAudioStartupPhase::Retryable; }
    MediaAudioStartupPhase phase() const { return m_phase; }

private:
    MediaAudioStartupPhase m_phase { MediaAudioStartupPhase::Idle };
};

} // namespace Harness
