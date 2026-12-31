// KZ_SKIN_CARD: the engine's skinning (wws23) worked out by the graphics card. The job (skin.cpp) hands over what a mesh needs, its bones' matrices and where the vertices would go, and writes none; the renderer has the
// card make them when a draw asks for them (gpu/skinning.cpp). Where a mesh would begin the job leaves a mark of 16 bytes. The engine uses that memory again and again, also for other vertices: a draw means a skinned mesh
// only if it begins where the mesh does and the mark is still there. Nothing else reads the vertices (kb, skin-card).
// Header only: the tests of either side are built without the other.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

constexpr std::uint32_t SKIN_MARK = 0x5B1A5C1D;                          // the upper half of a mark; the lower is the mesh's number, by which it is found again, and the second word is the first turned round
struct SkinMesh {
    float scale[4], offset[4]; std::uint32_t dst = 0, src = 0, type = 0, count = 0, bones = 0; // type 1: with two more directions, 20 bytes a vertex instead of 14; dst, src: addresses of the game
    std::uint64_t rows = 0, mark[2] = {};                                 // rows: where its matrices are, in bytes ever written: for each bone three rows of now and three of the frame before
};
struct SkinCard {
    static constexpr std::uint32_t SLOTS = 1 << 14, BONE = 96; struct Slot { std::atomic<std::uint32_t> ready{ 0 }; SkinMesh m; };
    std::uint8_t* map = nullptr; std::uint64_t size = 0; Slot* slots = nullptr; int mode = 0; // set by the renderer before the game runs; null: not used. mode 2: the job writes the vertices as well, and they are compared; 3: by turns of two seconds, the card in the odd ones (measuring)
    std::atomic<std::uint64_t> head{ 0 }; std::atomic<std::uint32_t> handed{ 0 };
    std::uint64_t room(std::uint32_t bytes) { for (;;) { const std::uint64_t at = head.fetch_add(bytes); if (at % size + bytes <= size) return at; } } // in one piece
    bool gone(std::uint64_t rows) const { return head.load(std::memory_order_relaxed) - rows > size - (size >> 3); }      // written over, or soon
    // Writes the mark, then hands the mesh over. The job says that it is done only after this, and no draw that means the mesh is read before that.
    void hand(SkinMesh& m, std::uint8_t* memory) { const std::uint32_t n = handed.fetch_add(1); if (mode == 2) std::memcpy(m.mark, memory + m.dst, 16); else { m.mark[0] = (std::uint64_t)SKIN_MARK << 32 | n; m.mark[1] = ~m.mark[0]; std::memcpy(memory + m.dst, m.mark, 16); } Slot& s = slots[n % SLOTS]; s.m = m; s.ready.store(n + 1, std::memory_order_release); }
};
inline SkinCard skin_card;
