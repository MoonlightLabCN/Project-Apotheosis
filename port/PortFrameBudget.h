// ============================================================================
// PortFrameBudget.h — Apotheosis: bounded, opt-in live-frame budget metrics.
//
// No WebKit or Windows dependencies: the driver supplies monotonic timestamps
// and engine-thread CPU milliseconds. All storage is fixed-size; recording and
// sampling allocate nothing. Engine thread only.
// ============================================================================

#pragma once

#include <cstddef>
#include <cstdint>

namespace WebCorePort {

enum class FrameRenderer : unsigned {
    Software = 0,
    Gpu = 1,
};

struct FrameMetrics {
    uint64_t frames = 0;
    uint64_t samples = 0;       // completed inter-present intervals (first frame only establishes t0)
    uint64_t late = 0;          // interval strictly greater than 16.7 ms
    uint64_t drops = 0;         // attempted live frames that did not present
    double cpuAvgMs = -1;
    double p50Ms = -1;
    double p95Ms = -1;
    uint64_t histogram[9] = {}; // <=4, <=8, <=16.7, <=33.4, <=50, <=100, <=250, <=500, >500 ms
};

struct FrameBudgetSnapshot {
    FrameMetrics all;
    FrameMetrics gpu;
    FrameMetrics software;
};

class FrameBudget {
public:
    static constexpr size_t reservoirCapacity = 256;
    static constexpr size_t histogramBucketCount = 9;
    static constexpr double lateThresholdMs = 16.7;

    void setEnabled(bool enabled) { m_enabled = enabled; }
    void reset();

    // timestampMs must be monotonic. The first frame on each renderer establishes
    // its baseline; subsequent frames contribute one interval sample.
    void recordFrame(FrameRenderer renderer, double timestampMs, double cpuMs);
    void recordDrop(FrameRenderer renderer);
    FrameBudgetSnapshot snapshot() const;

private:
    struct PathState {
        uint64_t frames = 0;
        uint64_t samples = 0;
        uint64_t late = 0;
        uint64_t drops = 0;
        double cpuTotalMs = 0;
        double lastTimestampMs = 0;
        bool hasTimestamp = false;
        uint64_t histogram[histogramBucketCount] = {};
        double reservoir[reservoirCapacity] = {};
        size_t reservoirCount = 0;
        size_t reservoirNext = 0;
    };

    static void record(PathState& state, double timestampMs, double cpuMs);
    static FrameMetrics metrics(const PathState& state);

    bool m_enabled = false;
    PathState m_all;
    PathState m_paths[2];
};

static_assert(FrameBudget::reservoirCapacity == 256, "perf reservoir capacity is part of the schema contract");

} // namespace WebCorePort
