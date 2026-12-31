#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <x86intrin.h>
typedef void* HANDLE; typedef unsigned long DWORD; typedef uint64_t DWORD_PTR; typedef int BOOL;
#define FALSE 0
#define THREAD_SET_INFORMATION 1
#define THREAD_QUERY_INFORMATION 2
enum { RelationProcessorCore = 0, RelationCache = 2 };
struct SYSTEM_LOGICAL_PROCESSOR_INFORMATION { DWORD_PTR ProcessorMask; int Relationship; struct { int Level = 0; } Cache; };
struct FakeT { uint64_t mask = 0xFFFF; unsigned cpu = 0; }; extern FakeT T[64]; extern int cur;
inline DWORD GetCurrentThreadId() { return cur; }
inline HANDLE OpenThread(int, int, DWORD i) { return (HANDLE)(uintptr_t)(i + 1); }
inline uint64_t SetThreadAffinityMask(HANDLE h, uint64_t m) { FakeT& t = T[(uintptr_t)h - 1]; if (!m) { printf("EMPTY MASK\n"); exit(1); } t.mask = m; if (!(m >> t.cpu & 1)) { int n = __builtin_popcountll(m), k = rand() % n; for (unsigned b = 0; b < 64; b++) if (m >> b & 1 && !k--) { t.cpu = b; break; } } return 1; }
inline DWORD GetCurrentProcessorNumber() { return T[cur].cpu; }
inline HANDLE GetCurrentProcess() { return 0; } inline HANDLE GetCurrentThread() { return (HANDLE)(uintptr_t)(cur + 1); }
inline BOOL GetProcessAffinityMask(HANDLE, DWORD_PTR* a, DWORD_PTR* s) { *a = *s = 0xFFFF; return 1; }
inline int test_caches = 1; /* how many third-level caches */
inline BOOL GetLogicalProcessorInformation(SYSTEM_LOGICAL_PROCESSOR_INFORMATION* p, DWORD* n) { const DWORD all = (8 + test_caches) * sizeof *p; if (!p) { *n = all; return 0; } *n = all; for (int i = 0; i < 8; i++) p[i] = { (DWORD_PTR)3 << 2 * i, 0 }; for (int i = 0; i < test_caches; i++) { p[8 + i] = { 0xFFFF, RelationCache }; p[8 + i].Cache.Level = 3; } return 1; }
inline int __popcnt64(uint64_t v) { return __builtin_popcountll(v); }
