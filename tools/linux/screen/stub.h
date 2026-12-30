#pragma once
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <functional>
#include <string>
using u8=uint8_t; using u16=uint16_t; using u32=uint32_t; using u64=uint64_t; using s32=int32_t; using s64=int64_t;
void kz_log(const char* f, ...);
#include <atomic>
inline std::atomic<unsigned> kz_refresh_ns{ 0 }, kz_beat_blank{ 0 }, kz_beat_count{ 0 }; inline std::atomic<unsigned long long> kz_refresh_at{ 0 };
