#include "helper.hh"

namespace low_latency {

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

namespace {

// CREATE_WAITABLE_TIMER_HIGH_RESOLUTION requires Windows 10 1803+. Resolve it
// at runtime (instead of importing it) so the layer still loads on older
// systems, where we fall back to a regular waitable timer armed with 1ms
// resolution via timeBeginPeriod(1).
constexpr DWORD CREATE_WAITABLE_TIMER_HIGH_RESOLUTION_FLAG = 0x00000002;

using PCreateWaitableTimerExW = HANDLE(WINAPI*)(LPCWSTR lpTimerName,
                                                LPSECURITY_ATTRIBUTES lpTimerAttributes,
                                                DWORD dwDesiredAccess,
                                                DWORD dwFlags);

HANDLE create_waitable_timer() {
    static const PCreateWaitableTimerExW create_ex = [] {
        const auto kernel32 = GetModuleHandleW(L"kernel32.dll");
        if (!kernel32) {
            return static_cast<PCreateWaitableTimerExW>(nullptr);
        }
        return reinterpret_cast<PCreateWaitableTimerExW>(
            reinterpret_cast<void*>(
                GetProcAddress(kernel32, "CreateWaitableTimerExW")));
    }();

    if (create_ex) {
        if (const auto timer = create_ex(nullptr, nullptr, 0,
                                         CREATE_WAITABLE_TIMER_HIGH_RESOLUTION_FLAG);
            timer) {
            return timer;
        }
        // Older Windows: retry without the high-resolution flag.
        if (const auto timer = create_ex(nullptr, nullptr, 0, 0); timer) {
            return timer;
        }
    }

    // Last resort: CreateWaitableTimerW has existed since Windows 2000 and is
    // imported normally; with timeBeginPeriod(1) it still gives ~1-2ms waits.
    // Note: some mingw-w64 headers declare its parameters in a different order
    // than MSDN; passing all-zero arguments (unnamed, auto-reset) is correct
    // under either ordering.
    return CreateWaitableTimerW(nullptr, FALSE, nullptr);
}

} // namespace

void enable_high_resolution_timers() {
    // Function-local static: initialized exactly once, on first use (never from
    // DllMain, avoiding loader-lock issues). The resolution is intentionally
    // never restored - the layer's whole purpose is low-latency pacing.
    [[maybe_unused]] static const bool enabled = [] {
        return timeBeginPeriod(1) == TIMERR_NOERROR;
    }();
}

bool high_resolution_sleep(std::chrono::nanoseconds duration) {
    using namespace std::chrono;

    // Sub-2ms waits are cheaper and more precise as a yield-spin; longer waits
    // go through the OS so the CPU is not burned. The caller re-checks its own
    // deadline after every return, so early wake-ups are corrected in the loop.
    constexpr auto MIN_TIMER_SLEEP = 2ms;
    if (duration < MIN_TIMER_SLEEP) {
        return false;
    }

    // One timer per thread: SetWaitableTimer re-arms an auto-reset timer, and
    // pacing can be driven from several threads (swapchain monitors, the
    // Anti-Lag input thread). Handles are reclaimed by the OS at process exit.
    thread_local const HANDLE timer = create_waitable_timer();
    if (!timer) {
        return false;
    }

    // SetWaitableTimer due times are in 100ns units; negative = relative.
    LARGE_INTEGER due_time{};
    due_time.QuadPart = -(duration.count() / 100);
    if (!SetWaitableTimer(timer, &due_time, 0, nullptr, nullptr, FALSE)) {
        return false;
    }

    WaitForSingleObject(timer, INFINITE);
    return true;
}

#else // !_WIN32

void enable_high_resolution_timers() {}

bool high_resolution_sleep(std::chrono::nanoseconds) {
    // Preserve the original yield-spin behaviour on other platforms.
    return false;
}

#endif // _WIN32

} // namespace low_latency