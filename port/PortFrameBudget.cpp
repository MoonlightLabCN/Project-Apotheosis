#include "PortFrameBudget.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace WebCorePort {
namespace {

constexpr double kBucketLimits[FrameBudget::histogramBucketCount] = {
    4.0, 8.0, 16.7, 33.4, 50.0, 100.0, 250.0, 500.0,
};

size_t bucketFor(double intervalMs)
{
    for (size_t i = 0; i < FrameBudget::histogramBucketCount - 1; ++i)
        if (intervalMs <= kBucketLimits[i])
            return i;
    return FrameBudget::histogramBucketCount - 1;
}

double percentile(const double* values, size_t count, double fraction)
{
    if (!count)
        return -1;
    // Nearest-rank percentile over the bounded recent-reservoir copy.
    const size_t rank = static_cast<size_t>(std::ceil(fraction * count));
    return values[rank ? rank - 1 : 0];
}

} // namespace

void FrameBudget::reset()
{
    m_all = PathState {};
    m_paths[0] = PathState {};
    m_paths[1] = PathState {};
}

void FrameBudget::record(PathState& state, double timestampMs, double cpuMs)
{
    ++state.frames;
    if (cpuMs >= 0)
        state.cpuTotalMs += cpuMs;
    if (state.hasTimestamp && timestampMs > state.lastTimestampMs) {
        const double intervalMs = timestampMs - state.lastTimestampMs;
        ++state.samples;
        if (intervalMs > lateThresholdMs)
            ++state.late;
        ++state.histogram[bucketFor(intervalMs)];
        state.reservoir[state.reservoirNext] = intervalMs;
        state.reservoirNext = (state.reservoirNext + 1) % reservoirCapacity;
        if (state.reservoirCount < reservoirCapacity)
            ++state.reservoirCount;
    }
    state.lastTimestampMs = timestampMs;
    state.hasTimestamp = true;
}

void FrameBudget::recordFrame(FrameRenderer renderer, double timestampMs, double cpuMs)
{
    if (!m_enabled)
        return;
    record(m_all, timestampMs, cpuMs);
    record(m_paths[renderer == FrameRenderer::Gpu ? 1 : 0], timestampMs, cpuMs);
}

void FrameBudget::recordDrop(FrameRenderer renderer)
{
    if (!m_enabled)
        return;
    ++m_all.drops;
    ++m_paths[renderer == FrameRenderer::Gpu ? 1 : 0].drops;
}

FrameMetrics FrameBudget::metrics(const PathState& state)
{
    FrameMetrics out;
    out.frames = state.frames;
    out.samples = state.samples;
    out.late = state.late;
    out.drops = state.drops;
    out.cpuAvgMs = state.frames ? state.cpuTotalMs / state.frames : -1;
    std::copy(std::begin(state.histogram), std::end(state.histogram), std::begin(out.histogram));

    double sorted[reservoirCapacity];
    std::copy_n(state.reservoir, state.reservoirCount, sorted);
    std::sort(sorted, sorted + state.reservoirCount);
    out.p50Ms = percentile(sorted, state.reservoirCount, 0.50);
    out.p95Ms = percentile(sorted, state.reservoirCount, 0.95);
    return out;
}

FrameBudgetSnapshot FrameBudget::snapshot() const
{
    FrameBudgetSnapshot out;
    out.all = metrics(m_all);
    out.gpu = metrics(m_paths[1]);
    out.software = metrics(m_paths[0]);
    return out;
}

} // namespace WebCorePort
