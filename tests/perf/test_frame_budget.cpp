#include "PortFrameBudget.h"
#include "PortPerfLog.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <string>
#include <vector>

namespace {

bool g_countAllocations = false;
size_t g_allocationCount = 0;

constexpr const char* kLegacyHeader =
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
    "tg_holes";

bool require(bool condition, const std::string& message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

class TempDir {
public:
    TempDir()
        : path(std::filesystem::temp_directory_path()
            / ("apotheosis-frame-budget-test-"
                + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        std::filesystem::create_directories(path);
    }

    ~TempDir()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    std::filesystem::path path;
};

std::vector<std::string> readLines(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> splitCsv(const std::string& line)
{
    std::vector<std::string> fields;
    size_t begin = 0;
    for (;;) {
        const size_t comma = line.find(',', begin);
        fields.push_back(line.substr(begin, comma == std::string::npos ? comma : comma - begin));
        if (comma == std::string::npos)
            return fields;
        begin = comma + 1;
    }
}

size_t column(const std::vector<std::string>& header, const std::string& name)
{
    const auto it = std::find(header.begin(), header.end(), name);
    return it == header.end() ? header.size() : static_cast<size_t>(it - header.begin());
}

WebCorePort::PerfRow makeRow()
{
    WebCorePort::PerfRow row;
    std::snprintf(row.kind, sizeof row.kind, "%s", "tick");
    std::snprintf(row.url, sizeof row.url, "%s", "example.com");
    row.total = 1;
    return row;
}

bool percentilesAndCpu()
{
    WebCorePort::FrameBudget budget;
    budget.setEnabled(true);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 1);
    double timestamp = 0;
    for (int i = 1; i <= 100; ++i)
        budget.recordFrame(WebCorePort::FrameRenderer::Gpu, timestamp += i, 3);
    const auto metrics = budget.snapshot().gpu;
    bool ok = require(metrics.frames == 101 && metrics.samples == 100, "frame and interval counts must be exact");
    ok &= require(metrics.p50Ms == 50 && metrics.p95Ms == 95,
        "nearest-rank p50/p95 must match the reservoir (got " + std::to_string(metrics.p50Ms)
            + "/" + std::to_string(metrics.p95Ms) + ")");
    ok &= require(std::abs(metrics.cpuAvgMs - (301.0 / 101.0)) < 1e-9,
        "CPU average must cover baseline and completed frames");
    return ok;
}

bool lateAndDropCounters()
{
    WebCorePort::FrameBudget budget;
    budget.setEnabled(true);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 1);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 16.7, 1); // exactly 16.7 ms is not late
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 36.7, 1); // 20 ms is late
    budget.recordDrop(WebCorePort::FrameRenderer::Gpu);
    budget.recordDrop(WebCorePort::FrameRenderer::Gpu);
    budget.recordDrop(WebCorePort::FrameRenderer::Software);
    const auto metrics = budget.snapshot();
    bool ok = require(metrics.gpu.late == 1 && metrics.gpu.drops == 2, "GPU late/drop counters must be independent");
    ok &= require(metrics.software.drops == 1 && metrics.software.late == 0, "software drops must not pollute GPU counters");
    ok &= require(metrics.all.late == 1 && metrics.all.drops == 3, "aggregate counters must sum both renderers");
    ok &= require(metrics.all.histogram[2] == 1 && metrics.all.histogram[3] == 1,
        "histogram must retain both 16.7 ms and 20 ms samples");
    return ok;
}

bool rendererPathsAreSeparate()
{
    WebCorePort::FrameBudget budget;
    budget.setEnabled(true);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 1);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 10, 1);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 20, 1);
    budget.recordFrame(WebCorePort::FrameRenderer::Software, 0, 2);
    budget.recordFrame(WebCorePort::FrameRenderer::Software, 40, 2);
    budget.recordFrame(WebCorePort::FrameRenderer::Software, 80, 2);
    const auto metrics = budget.snapshot();
    bool ok = require(metrics.gpu.p50Ms == 10 && metrics.gpu.p95Ms == 10, "GPU intervals must use the GPU baseline");
    ok &= require(metrics.software.p50Ms == 40 && metrics.software.p95Ms == 40, "software intervals must use the software baseline");
    ok &= require(metrics.gpu.cpuAvgMs == 1 && metrics.software.cpuAvgMs == 2, "CPU averages must be path-specific");
    ok &= require(metrics.all.frames == 6 && metrics.all.samples == 4, "aggregate metrics must include both paths");
    return ok;
}

bool reservoirAndMemoryAreBounded()
{
    static_assert(WebCorePort::FrameBudget::reservoirCapacity == 256, "reservoir capacity changed");
    static_assert(WebCorePort::FrameBudget::histogramBucketCount == 9, "histogram shape changed");
    static_assert(sizeof(WebCorePort::FrameBudget) <= 8192, "frame budget storage must stay bounded");
    WebCorePort::FrameBudget budget;
    budget.setEnabled(true);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 0);
    for (int i = 1; i <= 1000; ++i)
        budget.recordFrame(WebCorePort::FrameRenderer::Gpu, i * 5.0, 0);
    for (int i = 1; i <= 256; ++i)
        budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 5000 + i * 50.0, 0);
    const auto metrics = budget.snapshot().gpu;
    bool ok = require(metrics.frames == 1257 && metrics.samples == 1256, "counters must keep counting past reservoir capacity");
    ok &= require(metrics.p50Ms == 50 && metrics.p95Ms == 50, "percentiles must use only the most recent 256 intervals");
    uint64_t histogramTotal = 0;
    for (const auto count : metrics.histogram)
        histogramTotal += count;
    ok &= require(histogramTotal == 1256, "histogram must retain all samples while the reservoir stays bounded");
    return ok;
}

bool disabledPathDoesNoWork()
{
    WebCorePort::FrameBudget budget;
    g_allocationCount = 0;
    g_countAllocations = true;
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 1);
    budget.recordFrame(WebCorePort::FrameRenderer::Gpu, 20, 1);
    budget.recordDrop(WebCorePort::FrameRenderer::Gpu);
    const auto metrics = budget.snapshot();
    g_countAllocations = false;
    bool ok = require(g_allocationCount == 0, "disabled frame budget must not allocate");
    ok &= require(metrics.all.frames == 0 && metrics.all.samples == 0 && metrics.all.drops == 0,
        "disabled frame budget must not record state");
    ok &= require(metrics.all.p50Ms == -1 && metrics.all.cpuAvgMs == -1, "disabled metrics must stay empty");
    return ok;
}

bool csvSchemaAndMetrics(const TempDir& temp)
{
    const auto path = temp.path / "schema.csv";
    WebCorePort::PerfLog log;
    log.setPath(path.string().c_str());
    log.recordFrame(WebCorePort::FrameRenderer::Gpu, 0, 1);
    log.recordFrame(WebCorePort::FrameRenderer::Gpu, 10, 3);
    log.recordFrameDrop(WebCorePort::FrameRenderer::Gpu);
    require(!std::filesystem::exists(path), "frame sampling must not perform per-frame file I/O");
    log.append(makeRow());
    log.flush();
    const auto lines = readLines(path);
    bool ok = require(lines.size() == 2, "new schema file must contain one header and one row");
    if (!ok)
        return false;
    const auto header = splitCsv(lines[0]);
    const auto row = splitCsv(lines[1]);
    ok &= require(header.size() == 98 && row.size() == 98, "schema 2 must append 31 columns to the original 67");
    if (header.size() != 98 || row.size() != 98)
        return false;
    const auto legacy = splitCsv(kLegacyHeader);
    ok &= require(std::equal(legacy.begin(), legacy.end(), header.begin()), "original 67 column indices must remain stable");
    ok &= require(header[67] == "perf_schema" && row[67] == "2", "schema version must be appended at column 68");
    ok &= require(row[column(header, "fb_frames")] == "2", "CSV must include presented frame count");
    ok &= require(row[column(header, "fb_gpu_samples")] == "1", "CSV must include GPU interval samples");
    ok &= require(row[column(header, "fb_gpu_p50_ms")] == "10.00", "CSV must include GPU p50");
    ok &= require(row[column(header, "fb_gpu_drops")] == "1", "CSV must include GPU drops");
    ok &= require(row[column(header, "fb_gpu_cpu_avg_ms")] == "2.00", "CSV must include GPU CPU average");
    ok &= require(row[column(header, "fb_sw_frames")] == "0", "software columns must remain separate");
    return ok;
}

bool legacyHeaderMigrationDoesNotDuplicateOnReenable(const TempDir& temp)
{
    const auto path = temp.path / "legacy.csv";
    {
        std::ofstream output(path, std::ios::binary);
        output << kLegacyHeader << '\n';
    }
    WebCorePort::PerfLog log;
    log.setPath(path.string().c_str());
    log.append(makeRow());
    log.flush();
    log.append(makeRow());
    log.flush();
    const auto lines = readLines(path);
    bool ok = require(lines.size() == 4, "legacy file must gain one schema-2 header and two rows");
    if (!ok)
        return false;
    ok &= require(lines[0] == kLegacyHeader, "legacy header must remain untouched");
    ok &= require(splitCsv(lines[1]).size() == 98 && lines[1].find("perf_schema") != std::string::npos,
        "legacy file must receive the appended schema header");
    ok &= require(splitCsv(lines[2]).size() == 98 && splitCsv(lines[3]).size() == 98,
        "rows after migration must use schema 2");
    return ok;
}

} // namespace

void* operator new(size_t size)
{
    if (g_countAllocations)
        ++g_allocationCount;
    if (void* memory = std::malloc(size ? size : 1))
        return memory;
    throw std::bad_alloc();
}

void* operator new[](size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, size_t) noexcept { std::free(memory); }

int main()
{
    TempDir temp;
    bool ok = true;
    ok &= percentilesAndCpu();
    ok &= lateAndDropCounters();
    ok &= rendererPathsAreSeparate();
    ok &= reservoirAndMemoryAreBounded();
    ok &= disabledPathDoesNoWork();
    ok &= csvSchemaAndMetrics(temp);
    ok &= legacyHeaderMigrationDoesNotDuplicateOnReenable(temp);
    if (!ok)
        return 1;
    std::cout << "frame budget tests passed\n";
    return 0;
}
