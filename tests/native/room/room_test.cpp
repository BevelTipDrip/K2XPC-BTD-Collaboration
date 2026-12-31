#include <cstdint>
#include "windows.h"
#define _WIN32 1
#include "room.cpp"
FakeT T[64]; int cur;
int main() { // 0..5: workers (always), 6: elf08's, 7, 8: the helpers, 9: main (seat), 10: queue thread; as geometry goes: elf13 or elf08 on 6, then 7 and 8, all at random places before
    Seat* s[11]; for (cur = 0; cur < 11; cur++) s[cur] = room_join(cur == 7 || cur == 8, cur == 10); for (cur = 0; cur < 11; cur++) room_job(s[cur]), room_rest(s[cur]); long held3 = 0, n = 0, shared = 0, close = 0, late = 0;
    for (int r = 0; r < 200000; r++) {
        for (auto& t : T) { int k = rand() % __builtin_popcountll(t.mask); for (unsigned b = 0; b < 64; b++) if (t.mask >> b & 1 && !k--) { t.cpu = b; break; } } // Windows moves them about
        for (cur = 0; cur < 6; cur++) if (rand() & 1) room_job(s[cur]); else room_rest(s[cur]);
        { cur = 6; const RoomHold a(s[6], rand() & 1 ? 2 : 1); cur = 7; const RoomHold b(s[7], 3); cur = 8; const RoomHold c(s[8], 4); n++; held3 += a.held && b.held && c.held;
        const auto core = [](int i) { return T[i].cpu >> 1; }; close += core(6) == core(7) || core(6) == core(8) || core(7) == core(8);
        for (int o = 0; o < 6; o++) { cur = o; if (rand() & 1) room_job(s[o]); } for (int o = 0; o < 6; o++) for (int k = 6; k < 9; k++) shared += core(o) == core(k);
        cur = 10; if (T[10].mask != 0xC000) printf("queue thread's mask %lx\n", T[10].mask); for (int k = 0; k < 9; k++) if (core(k) == 7) printf("thread %d on the queue core, mask %lx, round %d\n", k, T[k].mask, r), exit(1);
        } for (int o = 0; o < 6; o++) late += T[o].mask != 0x3FFF; // geometry is done: everybody may go anywhere again, in the middle of his job too (builds 71 to 152: only with the next one)
    }
    cur = 0; for (int i = 0; i < 9; i++) { cur = i; room_job(s[i]); if (T[i].mask != 0x3FFF) printf("left behind: thread %d mask %lx\n", i, T[i].mask); }
    printf("%ld rounds: all three have a core %ld times, two of them the same one %ld times; still kept away from a free core afterwards: %ld\n", n, held3, close, late); return held3 != n || close || late;
}
