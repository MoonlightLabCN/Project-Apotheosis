// ============================================================================
// PortPerfLog.h — Apotheosis: portable perf CSV ring and last-navigation snapshot.
//
// Kept independent of WebKit so the logging lifecycle can be regression-tested on
// the host. Engine thread only, like the rest of WebCoreDriver's perf state.
// ============================================================================

#pragma once

#include "PortFrameBudget.h"

#include <string>

namespace WebCorePort {

struct PerfRow {
    unsigned seq = 0;
    char kind[12] = { 0 };    // nav | scroll | tick | click
    char url[192] = { 0 };
    // Phase durations in ms; < 0 means "phase does not apply" -> empty CSV cell.
    double total = -1, netCommit = -1, netLoad = -1, settle = -1, styleLayout = -1,
           renderUpdate = -1, flush = -1, backing = -1, paint = -1, readback = -1,
           swap = -1, blit = -1;
    double domReady = -1;     // no column of its own; ms_net_load falls back to it
    int frames = -1, subStarted = -1, subOk = -1, subFail = -1;
    int gpu = 0, dfg = 0, w = 0, h = 0;
    int dirtyFull = -1, dirtyPartial = -1;
    int dirtySrcNeedsDisplay = -1, dirtySrcStoreCreated = -1, dirtySrcSizeChange = -1,
        dirtySrcScaleChange = -1, dirtySrcSetNeedsDisplay = -1, dirtySrcForceDirty = -1;
    int tgHoles = -1;
    double netDns = -1, netConnect = -1, netTls = -1, netTtfb = -1;
    int httpVer = -1;
    int rasterPending = -1;
    int rasterDone = -1, rasterPosted = -1, rasterCancelled = -1, rasterBlocked = -1;
    int rasterDeferred = -1;
    int wakes = -1;
    double tFirstByte = -1, tFirstPaint = -1, tLoad = -1, tSettle = -1;
    int nScripts = -1, nSubres = -1;
    int netSubN = -1, netSubConn = -1, netSubH1 = -1;
    double netSubTtfb = -1, netSubLast = -1;
    char settleWhy[16] = { 0 };
    double msTickCb = -1, msOffPump = -1;
    int pumpTicks = -1;
    double offJs = -1, offParse = -1, offStyle = -1, offDecode = -1, offTimer = -1,
           offDispatch = -1, offOther = -1;
    int offDispatchN = -1;
    int styleN = -1, layoutN = -1, timerN = -1;
};

class PerfLog {
public:
    bool enabled() const { return m_on; }

    // Flushes the old destination before disabling or switching files. The
    // last-completed-nav snapshot deliberately survives every transition.
    void setPath(const char* path);
    void append(const PerfRow& row);
    void flush();
    int bufferedRows() const { return m_rows; }
    int lastNav(char* out, int len) const;
    void recordFrame(FrameRenderer renderer, double timestampMs, double cpuMs)
    {
        if (m_on)
            m_frameBudget.recordFrame(renderer, timestampMs, cpuMs);
    }
    void recordFrameDrop(FrameRenderer renderer)
    {
        if (m_on)
            m_frameBudget.recordDrop(renderer);
    }

private:
    void flushLocked();

    std::string m_path;
    bool m_on = false;
    bool m_headerDone = false;
    PerfRow m_ring[256];
    int m_rows = 0;
    unsigned m_seq = 0;
    PerfRow m_lastNav {};
    bool m_hasLastNav = false;
    FrameBudget m_frameBudget;
};

} // namespace WebCorePort
