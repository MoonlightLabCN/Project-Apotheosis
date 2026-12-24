#include "PortPerfLog.h"

#include <cstdio>
#include <cstring>

namespace WebCorePort {
namespace {

// Column order is part of the perf.csv analysis contract. New fields are appended.
const char* const kPerfHeader =
    "seq,kind,url,ms_total,ms_net_commit,ms_net_load,ms_settle,ms_style_layout,ms_render_update,"
    "ms_flush,ms_backing,ms_paint,ms_readback,ms_swap,ms_blit,frames,subres_started,subres_ok,"
    "subres_fail,gpu,dfg,w,h,dirty_full,dirty_partial,net_dns,net_connect,net_tls,net_ttfb,http_ver,"
    "raster_pending,raster_done,raster_posted,raster_cancelled,raster_blocked,wake_count,"
    "t_firstbyte,t_commit,t_dcl,t_firstpaint,t_load,t_settle,n_scripts,n_subres,"
    "raster_deferred,"
    "net_sub_n,net_sub_conn,net_sub_h1,net_sub_ttfb,net_sub_last,settle_why,"
    "ms_tick_cb,ms_offpump,pump_ticks,"
    "off_js,off_parse,off_style,off_decode,off_timer,off_dispatch,off_disp_n,off_other,"
    "style_n,layout_n,timer_n,"
    "dirty_src,"
    "tg_holes\n";

void formatDouble(char* buf, size_t cap, double value)
{
    if (value < 0)
        buf[0] = '\0';
    else
        std::snprintf(buf, cap, "%.2f", value);
}

void formatInt(char* buf, size_t cap, int value)
{
    if (value < 0)
        buf[0] = '\0';
    else
        std::snprintf(buf, cap, "%d", value);
}

bool isNav(const PerfRow& row)
{
    return row.kind[0] == 'n';
}

FILE* openFile(const char* path, const char* mode)
{
#ifdef _MSC_VER
    FILE* fp = nullptr;
    return ::fopen_s(&fp, path, mode) == 0 ? fp : nullptr;
#else
    return std::fopen(path, mode);
#endif
}

} // namespace

void PerfLog::setPath(const char* path)
{
    if (!path || !*path) {
        flush();
        m_on = false;
        m_path.clear();
        m_headerDone = false;
        return;
    }

    // A path switch must not strand rows buffered for the previous destination.
    flush();
    m_path = path;
    m_on = true;
    m_headerDone = false;
    FILE* fp = nullptr;
    fp = openFile(m_path.c_str(), "rb");
    if (fp) {
        std::fseek(fp, 0, SEEK_END);
        m_headerDone = std::ftell(fp) > 0;
        std::fclose(fp);
    }
}

void PerfLog::append(const PerfRow& row)
{
    if (!m_on)
        return;
    PerfRow completed = row;
    completed.seq = ++m_seq;
    if (isNav(completed)) {
        m_lastNav = completed;
        m_hasLastNav = true;
    }
    if (m_rows < static_cast<int>(sizeof(m_ring) / sizeof(m_ring[0])))
        m_ring[m_rows++] = completed;
}

void PerfLog::flushLocked()
{
    if (!m_on || m_path.empty() || !m_rows)
        return;
    FILE* fp = nullptr;
    fp = openFile(m_path.c_str(), "ab");
    if (!fp) {
        m_rows = 0; // An unwritable path must not make the ring grow forever.
        return;
    }
    if (!m_headerDone) {
        std::fputs(kPerfHeader, fp);
        m_headerDone = true;
    }
    for (int i = 0; i < m_rows; ++i) {
        const PerfRow& r = m_ring[i];
        const double values[12] = { r.total, r.netCommit, r.netLoad, r.settle, r.styleLayout,
                                    r.renderUpdate, r.flush, r.backing, r.paint, r.readback,
                                    r.swap, r.blit };
        char d[12][16];
        for (int k = 0; k < 12; ++k)
            formatDouble(d[k], sizeof d[k], values[k]);
        const int ints[4] = { r.frames, r.subStarted, r.subOk, r.subFail };
        char n[4][12];
        for (int k = 0; k < 4; ++k)
            formatInt(n[k], sizeof n[k], ints[k]);
        char df[12], dp[12];
        formatInt(df, sizeof df, r.dirtyFull);
        formatInt(dp, sizeof dp, r.dirtyPartial);
        const double netValues[4] = { r.netDns, r.netConnect, r.netTls, r.netTtfb };
        char nt[4][16];
        for (int k = 0; k < 4; ++k)
            formatDouble(nt[k], sizeof nt[k], netValues[k]);
        char hv[12];
        formatInt(hv, sizeof hv, r.httpVer);
        const int rasterValues[5] = { r.rasterPending, r.rasterDone, r.rasterPosted,
                                      r.rasterCancelled, r.rasterBlocked };
        char rs[5][12];
        for (int k = 0; k < 5; ++k)
            formatInt(rs[k], sizeof rs[k], rasterValues[k]);
        char wk[12];
        formatInt(wk, sizeof wk, r.wakes);
        const double timeline[6] = { r.tFirstByte, r.netCommit, r.domReady, r.tFirstPaint,
                                     r.tLoad, r.tSettle };
        char tl[6][16];
        for (int k = 0; k < 6; ++k)
            formatDouble(tl[k], sizeof tl[k], timeline[k]);
        char nsc[12], nsr[12], rdf[12];
        formatInt(nsc, sizeof nsc, r.nScripts);
        formatInt(nsr, sizeof nsr, r.nSubres);
        formatInt(rdf, sizeof rdf, r.rasterDeferred);
        const int subInts[3] = { r.netSubN, r.netSubConn, r.netSubH1 };
        char sb[3][12];
        for (int k = 0; k < 3; ++k)
            formatInt(sb[k], sizeof sb[k], subInts[k]);
        char sbt[16], sbl[16];
        formatDouble(sbt, sizeof sbt, r.netSubTtfb);
        formatDouble(sbl, sizeof sbl, r.netSubLast);
        char tcb[16], offp[16], pt[12];
        formatDouble(tcb, sizeof tcb, r.msTickCb);
        formatDouble(offp, sizeof offp, r.msOffPump);
        formatInt(pt, sizeof pt, r.pumpTicks);
        const double offValues[7] = { r.offJs, r.offParse, r.offStyle, r.offDecode, r.offTimer,
                                      r.offDispatch, r.offOther };
        char of[7][16];
        for (int k = 0; k < 7; ++k)
            formatDouble(of[k], sizeof of[k], offValues[k]);
        char ofn[12];
        formatInt(ofn, sizeof ofn, r.offDispatchN);
        const int passInts[3] = { r.styleN, r.layoutN, r.timerN };
        char pc[3][12];
        for (int k = 0; k < 3; ++k)
            formatInt(pc[k], sizeof pc[k], passInts[k]);
        char ds[48];
        if (r.dirtySrcNeedsDisplay < 0)
            ds[0] = '\0';
        else
            std::snprintf(ds, sizeof ds, "%d/%d/%d/%d/%d/%d",
                r.dirtySrcNeedsDisplay, r.dirtySrcStoreCreated, r.dirtySrcSizeChange,
                r.dirtySrcScaleChange, r.dirtySrcSetNeedsDisplay,
                r.dirtySrcForceDirty > 0 ? 1 : 0);
        char tgh[12];
        formatInt(tgh, sizeof tgh, r.tgHoles);
        std::fprintf(fp, "%u,%s,%s", r.seq, r.kind, r.url);
        std::fprintf(fp, ",%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s",
            d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7], d[8], d[9], d[10], d[11]);
        std::fprintf(fp, ",%s,%s,%s,%s,%d,%d,%d,%d,%s,%s",
            n[0], n[1], n[2], n[3], r.gpu, r.dfg, r.w, r.h, df, dp);
        std::fprintf(fp, ",%s,%s,%s,%s,%s", nt[0], nt[1], nt[2], nt[3], hv);
        std::fprintf(fp, ",%s,%s,%s,%s,%s,%s", rs[0], rs[1], rs[2], rs[3], rs[4], wk);
        std::fprintf(fp, ",%s,%s,%s,%s,%s,%s,%s,%s",
            tl[0], tl[1], tl[2], tl[3], tl[4], tl[5], nsc, nsr);
        std::fprintf(fp, ",%s,%s,%s,%s,%s,%s", rdf, sb[0], sb[1], sb[2], sbt, sbl);
        std::fprintf(fp, ",%s,%s,%s,%s", r.settleWhy, tcb, offp, pt);
        std::fprintf(fp, ",%s,%s,%s,%s,%s,%s,%s,%s",
            of[0], of[1], of[2], of[3], of[4], of[5], ofn, of[6]);
        std::fprintf(fp, ",%s,%s,%s,%s,%s\n", pc[0], pc[1], pc[2], ds, tgh);
    }
    std::fclose(fp);
    m_rows = 0;
}

void PerfLog::flush()
{
    flushLocked();
}

int PerfLog::lastNav(char* out, int len) const
{
    if (!out || len <= 0)
        return 0;
    out[0] = '\0';
    if (!m_hasLastNav) {
        std::snprintf(out, static_cast<size_t>(len), "perf off 或无导航记录");
        return 0;
    }
    auto ms = [](double value, char* buf, size_t cap) {
        if (value >= 0)
            std::snprintf(buf, cap, "%.0fms", value);
        else
            std::snprintf(buf, cap, "-");
    };
    char bNet[24], bStyle[24], bRender[24], bPaint[24], bBack[24], bTotal[24];
    ms(m_lastNav.netTtfb, bNet, sizeof bNet);
    ms(m_lastNav.styleLayout, bStyle, sizeof bStyle);
    ms(m_lastNav.renderUpdate, bRender, sizeof bRender);
    ms(m_lastNav.paint, bPaint, sizeof bPaint);
    ms(m_lastNav.backing, bBack, sizeof bBack);
    ms(m_lastNav.total, bTotal, sizeof bTotal);
    int n = std::snprintf(out, static_cast<size_t>(len),
        "total=%s ttfb=%s 样式布局=%s 渲染更新=%s 绘制=%s 后备=%s 帧=%d 子资源 ok=%d fail=%d gpu=%d",
        bTotal, bNet, bStyle, bRender, bPaint, bBack,
        m_lastNav.frames, m_lastNav.subOk, m_lastNav.subFail, m_lastNav.gpu);
    return n < 0 ? 0 : n;
}

} // namespace WebCorePort
