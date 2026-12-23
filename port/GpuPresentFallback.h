#pragma once

// Apotheosis: portable policy for the GPU direct-present path. The driver supplies
// its GLContext and paint callback; host tests supply fakes with the same tiny
// interface. A failed make-current/paint/swap latches software fallback so a dead
// context is not retried once per animation frame.

#include "WebCoreDriver.h"

enum : int {
    kGpuErrMakeContextCurrent = -24,
    kGpuErrSwapBuffers = -25,
    kGpuErrGl = -26,
    kGpuErrUnavailable = -27,
};

struct GpuPresentResult {
    int status;
    WebCorePaintPath path;
};

class GpuPresentLatch {
public:
    bool canAttempt() const { return !m_latched; }
    int error() const { return m_error; }

    void latch(int error)
    {
        if (!m_latched)
            m_error = error;
        m_latched = true;
    }

    // Apotheosis: only an explicit context recovery (WebCoreGpuInit) clears this.
    void reset()
    {
        m_latched = false;
        m_error = 0;
    }

private:
    bool m_latched { false };
    int m_error { 0 };
};

template<typename Gl, typename Paint>
GpuPresentResult runGpuPresent(GpuPresentLatch& latch, Gl& gl, Paint&& paint)
{
    if (!latch.canAttempt())
        return { kGpuErrUnavailable, WEBCORE_PAINT_PATH_SOFTWARE };

    // Discard a stale GL error before attempting this frame. Do not loop: a
    // broken driver must never turn error draining into an unbounded spin.
    (void)gl.glError();
    if (!gl.makeContextCurrent()) {
        latch.latch(kGpuErrMakeContextCurrent);
        return { latch.error(), WEBCORE_PAINT_PATH_SOFTWARE };
    }

    paint();
    const unsigned paintError = gl.glError();
    if (paintError) {
        latch.latch(kGpuErrGl);
        return { latch.error(), WEBCORE_PAINT_PATH_SOFTWARE };
    }

    if (!gl.swapBuffers()) {
        latch.latch(kGpuErrSwapBuffers);
        return { latch.error(), WEBCORE_PAINT_PATH_SOFTWARE };
    }
    if (gl.glError()) {
        latch.latch(kGpuErrGl);
        return { latch.error(), WEBCORE_PAINT_PATH_SOFTWARE };
    }
    return { 0, WEBCORE_PAINT_PATH_GPU_PRESENT };
}

template<typename Gl, typename Paint, typename SoftwareFallback>
GpuPresentResult presentWithSoftwareFallback(GpuPresentLatch& latch, Gl& gl,
                                             Paint&& paint, SoftwareFallback&& software)
{
    GpuPresentResult result = runGpuPresent(latch, gl, paint);
    if (result.path != WEBCORE_PAINT_PATH_GPU_PRESENT) {
        // The fallback owns rgba: it must paint a complete software frame even
        // when the failed GPU attempt had already rendered into the swap chain.
        result.status = software();
        result.path = WEBCORE_PAINT_PATH_SOFTWARE;
    }
    return result;
}

// UI-thread mirror of the driver's result. The display must follow the path that
// actually produced THIS frame, never the mode that was active when it was queued.
class GpuPresentHostState {
public:
    bool update(WebCorePaintPath path)
    {
        if (path == WEBCORE_PAINT_PATH_NONE)
            return false;
        const bool present = path == WEBCORE_PAINT_PATH_GPU_PRESENT;
        const bool changed = present != m_present;
        m_present = present;
        return changed;
    }

    bool present() const { return m_present; }

private:
    bool m_present { false };
};
