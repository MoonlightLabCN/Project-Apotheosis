#include "GpuPresentFallback.h"

#include <cstdint>
#include <iostream>
#include <vector>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

struct FakeGl {
    bool current { true };
    bool swap { true };
    unsigned swapError { 0 };
    int makeCalls { 0 };
    int paintCalls { 0 };
    int swapCalls { 0 };
    std::vector<unsigned> errors;

    unsigned glError()
    {
        if (errors.empty())
            return 0;
        const unsigned error = errors.front();
        errors.erase(errors.begin());
        return error;
    }

    bool makeContextCurrent()
    {
        ++makeCalls;
        return current;
    }

    bool swapBuffers()
    {
        ++swapCalls;
        if (swapError)
            errors.push_back(swapError);
        return swap;
    }
};

bool successfulPresentNeedsNoSoftware()
{
    GpuPresentLatch latch;
    GpuPresentHostState host;
    host.update(WEBCORE_PAINT_PATH_GPU_PRESENT);
    FakeGl gl;
    int paints = 0;
    int fallbacks = 0;
    const auto result = presentWithSoftwareFallback(latch, gl, [&] { ++paints; }, [&] {
        ++fallbacks;
        return 0;
    });
    return require(result.status == 0 && result.path == WEBCORE_PAINT_PATH_GPU_PRESENT,
                   "successful swap reports GPU present")
        && require(paints == 1 && fallbacks == 0, "successful present must not paint software")
        && require(!host.update(result.path) && host.present(), "host stays on GPU present");
}

bool makeCurrentFailureFallsBackOnceAndFillsRGBA()
{
    GpuPresentLatch latch;
    GpuPresentHostState host;
    host.update(WEBCORE_PAINT_PATH_GPU_PRESENT);
    FakeGl gl;
    gl.current = false;
    std::vector<uint8_t> rgba(16, 0);
    int fallbacks = 0;
    const auto result = presentWithSoftwareFallback(latch, gl, [&] {}, [&] {
        ++fallbacks;
        for (auto& byte : rgba)
            byte = 0x5a;
        return 0;
    });
    bool ok = true;
    ok &= require(result.status == 0 && result.path == WEBCORE_PAINT_PATH_SOFTWARE,
                  "make-current failure reports successful software fallback");
    ok &= require(latch.error() == kGpuErrMakeContextCurrent, "make-current error is preserved");
    ok &= require(fallbacks == 1 && rgba[0] == 0x5a && rgba[15] == 0x5a,
                  "software fallback fills the complete RGBA buffer");
    ok &= require(host.update(result.path) && !host.present(), "host switches to software display");

    // Even if the fake driver recovers, the failed context stays latched. Ten
    // animation frames must not issue ten more make-current attempts.
    gl.current = true;
    for (int i = 0; i < 10; ++i) {
        const auto next = presentWithSoftwareFallback(latch, gl, [&] {}, [&] { return 0; });
        ok &= require(next.path == WEBCORE_PAINT_PATH_SOFTWARE, "latched frame stays software");
    }
    ok &= require(gl.makeCalls == 1 && gl.paintCalls == 0 && gl.swapCalls == 0,
                  "latched context has no per-frame GL retry storm");
    return ok;
}

bool swapFailureIsCheckedAndLatched()
{
    GpuPresentLatch latch;
    FakeGl gl;
    gl.swap = false;
    int fallbacks = 0;
    const auto result = presentWithSoftwareFallback(latch, gl, [&] {}, [&] {
        ++fallbacks;
        return 0;
    });
    bool ok = require(result.status == 0 && result.path == WEBCORE_PAINT_PATH_SOFTWARE,
                      "swap failure still returns a usable software frame");
    ok &= require(latch.error() == kGpuErrSwapBuffers && fallbacks == 1,
                  "swap failure is checked rather than reported as kOK GPU present");
    const auto explicitResult = runGpuPresent(latch, gl, [&] {});
    ok &= require(explicitResult.status == kGpuErrUnavailable,
                  "explicit composite returns negative after the latch");
    ok &= require(gl.makeCalls == 1 && gl.swapCalls == 1,
                  "swap failure does not retry on the next frame");
    return ok;
}

bool glFailuresAlsoLatch()
{
    bool ok = true;
    for (bool afterSwap : { false, true }) {
        GpuPresentLatch latch;
        FakeGl gl;
        if (afterSwap)
            gl.swapError = 0x0502; // GL_INVALID_OPERATION
        const auto result = presentWithSoftwareFallback(latch, gl, [&] {
            if (!afterSwap)
                gl.errors.push_back(0x0502); // GL_INVALID_OPERATION
        }, [&] { return 0; });
        ok &= require(latch.error() == kGpuErrGl && result.path == WEBCORE_PAINT_PATH_SOFTWARE,
                      "GL error latches software fallback");
        ok &= require(gl.makeCalls == 1, "GL error prevents later make-current retries");
    }
    return ok;
}

bool explicitRecoveryRearmsPresent()
{
    GpuPresentLatch latch;
    FakeGl gl;
    gl.current = false;
    auto result = runGpuPresent(latch, gl, [&] {});
    bool ok = require(result.status == kGpuErrMakeContextCurrent,
                      "explicit present exposes make-current failure");
    latch.reset(); // WebCoreGpuInit successfully created a fresh context.
    gl.current = true;
    result = runGpuPresent(latch, gl, [&] {});
    ok &= require(result.status == 0 && result.path == WEBCORE_PAINT_PATH_GPU_PRESENT,
                  "context recovery rearms GPU present");
    return ok;
}

bool softwareFailureRemainsAnError()
{
    GpuPresentLatch latch;
    FakeGl gl;
    gl.swap = false;
    const auto result = presentWithSoftwareFallback(latch, gl, [&] {}, [&] { return -7; });
    return require(result.status == -7 && result.path == WEBCORE_PAINT_PATH_SOFTWARE,
                   "failed software fallback must not masquerade as a successful GPU frame")
        && require(latch.error() == kGpuErrSwapBuffers, "software error preserves the GPU cause");
}

} // namespace

int main()
{
    bool ok = true;
    ok &= successfulPresentNeedsNoSoftware();
    ok &= makeCurrentFailureFallsBackOnceAndFillsRGBA();
    ok &= swapFailureIsCheckedAndLatched();
    ok &= glFailuresAlsoLatch();
    ok &= explicitRecoveryRearmsPresent();
    ok &= softwareFailureRemainsAnError();
    if (!ok)
        return 1;
    std::cout << "GPU present fallback tests passed\n";
    return 0;
}
