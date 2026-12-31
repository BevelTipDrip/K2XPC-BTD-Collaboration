// What spurs.cpp needs besides (numbers/stubs.cpp).
#include <map>
#include <string>
#include <mutex>
#include "../../../runtime/src/spurs.h"
#include "../../../runtime/src/hle.h"
std::map<std::string, ImportFn>& imports();
void import_register(const char* n, ImportFn f) { imports()[n] = f; }
u32 event_queue_push(u32, u64, u64, u64, u64) { return 0; }
void late_wait_now() {}
int lod_percent() { return 100; }
PPU_FUNC(orig_0039E068) {} PPU_FUNC(orig_0039E1E8) {}
u32 svc_alloc(u32, u32) { return 0; }
void thread_critical() {}
GuestThread* thread_self() { return nullptr; }
