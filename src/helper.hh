#ifndef HELPER_HH_
#define HELPER_HH_

#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>

#include <chrono>

namespace low_latency {

#define THROW_NOT_VKSUCCESS(x)                                                 \
    do {                                                                       \
        if (const auto result = x; result != VK_SUCCESS) {                     \
            throw result;                                                      \
        }                                                                      \
    } while (0)

// Requests 1ms process-wide timer resolution on Windows via timeBeginPeriod so
// that OS waits used for frame pacing are not quantized to the default ~15.6ms
// system tick. No-op on other platforms. Safe to call multiple times.
void enable_high_resolution_timers();

// Sleeps for `duration` using a high-resolution waitable timer on Windows
// (sub-millisecond precision), falling back to a plain waitable timer with 1ms
// resolution where CREATE_WAITABLE_TIMER_HIGH_RESOLUTION is unavailable.
// Returns false - without sleeping - when the duration is too short to justify
// arming a timer, or on platforms without this helper, leaving the caller to
// yield-spin instead.
bool high_resolution_sleep(std::chrono::nanoseconds duration);

} // namespace low_latency

#endif