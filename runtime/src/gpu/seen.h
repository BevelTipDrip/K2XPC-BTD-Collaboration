// TEST (the Steam Deck): KZ_PACE_LOG=file: when each frame was handed over and when it was really on the screen. A thread of its own waits for that (VK_KHR_present_wait) and looks at the clock.
#pragma once
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
struct PaceRow { u32 kind, frame; u64 a, b, c, d, e; }; // 1: a frame: d the call, e its return. 4: shown: a
static FILE* pace_file; static std::mutex pace_file_mutex, to_wait_mutex; static std::recursive_mutex shown_mutex; static std::condition_variable to_wait_cv; static std::deque<std::pair<u64, u32>> to_wait; static u64 present_id; static u32 present_n; static PFN_vkWaitForPresentKHR wait_shown;
static void pace_row(const PaceRow& r) { std::lock_guard g(pace_file_mutex); fwrite(&r, sizeof r, 1, pace_file); }
static void nobody_waits() { std::lock_guard g(to_wait_mutex); to_wait.clear(); present_id = 0; } // with shown_mutex held: the swapchain goes
static void shown_main() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); for (u32 k = 0;;) {
        std::pair<u64, u32> w; { std::unique_lock g(to_wait_mutex); to_wait_cv.wait(g, [] { return !to_wait.empty(); }); w = to_wait.front(); to_wait.pop_front(); }
        { std::lock_guard g(shown_mutex); if (swap && wait_shown(vk.dev, swap, w.first, 100000000) == VK_SUCCESS) pace_row({ 4, w.second, gcm_time_ns(), 0, 0, 0, 0 }); } if (++k % 64 == 0) { std::lock_guard g(pace_file_mutex); fflush(pace_file); } }
}
static VkResult seen_present(VkQueue q, const VkPresentInfoKHR* i) {
    if (!pace_file) return vkQueuePresentKHR(q, i); VkPresentInfoKHR p = *i; VkPresentIdKHR id{ VK_STRUCTURE_TYPE_PRESENT_ID_KHR }; u64 k = 0; if (wait_shown) { k = ++present_id; id.swapchainCount = 1; id.pPresentIds = &k; id.pNext = p.pNext; p.pNext = &id; }
    const u64 call = gcm_time_ns(); const VkResult r = vkQueuePresentKHR(q, &p); const u32 n = present_n++; pace_row({ 1, n, 0, 0, 0, call, gcm_time_ns() }); if (wait_shown) { { std::lock_guard g(to_wait_mutex); to_wait.push_back({ k, n }); } to_wait_cv.notify_one(); } return r;
}
static void seen_start(bool tells) {
    const char* e = getenv("KZ_PACE_LOG"); if (!e || !*e || !(pace_file = fopen(e, "wb"))) return; if (tells && (wait_shown = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(vk.dev, "vkWaitForPresentKHR"))) std::thread(shown_main).detach();
    kz_log("KZ_PACE_LOG: this driver %s when a frame was shown", wait_shown ? "tells" : "does not tell");
}
