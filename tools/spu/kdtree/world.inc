struct Rng { u64 s; u32 u() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (u32)(s >> 16); } u32 n(u32 k) { return u() % k; } float f() { return (u() & 0xFFFFFF) / 16777216.f; } float f(float a, float b) { return a + (b - a) * f(); } };
struct V3 { float x, y, z; V3 operator+(V3 b) const { return { x + b.x, y + b.y, z + b.z }; } V3 operator-(V3 b) const { return { x - b.x, y - b.y, z - b.z }; } V3 operator*(float k) const { return { x * k, y * k, z * k }; } };
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } static V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; } static V3 norm(V3 a) { const float l = std::sqrt(dot(a, a)); return l > 0 ? a * (1 / l) : V3{ 1, 0, 0 }; }
struct World {
    Image& m; Rng& r; u32 next, end; u32 kinds = ~0u; bool plain = false;
    void w8(u32 ea, u32 v) { m.before[ea & ~127u].set(ea & 127, (u8)v); } void w16(u32 ea, u32 v) { w8(ea, v >> 8); w8(ea + 1, v); } void w32(u32 ea, u32 v) { w16(ea, v >> 16); w16(ea + 2, v); } void wf(u32 ea, float f) { u32 v; memcpy(&v, &f, 4); w32(ea, v); } void w3(u32 ea, V3 v) { wf(ea, v.x); wf(ea + 4, v.y); wf(ea + 8, v.z); }
    u32 room(u32 size, u32 align = 16) { next = (next + align - 1) & ~(align - 1); const u32 ea = next; next += size; for (u32 l = ea & ~127u; l < next + 512; l += 128) { Line& k = m.before[l]; if (k.known[0] != ~0ull || k.known[1] != ~0ull) for (u32 i = 0; i < 128; i++) if (!k.has(i)) k.set(i, 0); } if (next > end) { fprintf(stderr, "no room\n"); exit(1); } return ea; }
    V3 v3(float s) { return { r.f(-s, s), r.f(-s, s), r.f(-s, s) }; }
    void matrix(u32 ea, float at, bool still) { V3 a = norm(v3(1)), b = norm(cross(a, v3(1))), c = cross(a, b); if (still) a = { 1, 0, 0 }, b = { 0, 1, 0 }, c = { 0, 0, 1 }; w3(ea, a); w3(ea + 16, b); w3(ea + 32, c); w3(ea + 48, v3(at)); wf(ea + 60, 1); }
    void convex(u32 s, u32 kind) { // into 160 bytes at s
        w32(s + 12, kind); w32(s + 8, r.u()); const float size = r.f(.2f, 1.6f);
        switch (kind) {
        case 3: wf(s + 16, size); break;
        case 4: { const V3 p0 = v3(1.5f), p1 = r.n(20) ? v3(1.5f) : p0, ax = norm(p1 - p0), u = norm(cross(ax, v3(1))), v = cross(u, ax); wf(s + 16, r.n(3) ? r.f(0, .1f) : 0); wf(s + 20, r.f(.1f, 1)); w3(s + 32, p0); w3(s + 48, p1); w3(s + 64, u); w3(s + 80, r.n(8) ? v : v * -1); break; }
        case 5: wf(s + 16, 0); for (u32 i = 0; i < 3; i++) { w3(s + 32 + i * 16, v3(2.5f)); } if (!r.n(30)) for (u32 i = 0; i < 12; i++) w32(s + 64 + i, 0); break;
        case 6: wf(s + 16, r.n(3) ? r.f(0, .1f) : 0); w3(s + 32, { r.f(.1f, 1.5f), r.f(.1f, 1.5f), r.f(.1f, 1.5f) }); if (!r.n(4)) { const float k = r.n(4) * .25f; w3(s + 32, { k, k, .5f }); wf(s + 16, 0); } break;
        case 7: { const V3 p0 = v3(1.2f); wf(s + 16, r.n(12) ? r.f(.05f, 1) : r.n(2) ? 0 : 1.5f); w3(s + 32, p0); w3(s + 48, r.n(8) ? v3(1.2f) : r.n(2) ? p0 : p0 + v3(1e-4f)); break; }
        case 8: case 9: { const u32 n = r.n(20) ? 4 + r.n(9) : r.n(3), planes = room(n * 16 + 16), at = kind == 8 ? 80 : 20; for (u32 i = 0; i < n; i++) { const V3 d = r.n(4) ? norm(v3(1)) : V3{ i % 3 == 0 ? 1.f : 0.f, i % 3 == 1 ? -1.f : 0.f, i % 3 == 2 ? 1.f : 0.f }; w3(planes + i * 16, d); wf(planes + i * 16 + 12, -r.f(.2f, 1.5f)); } w32(s + at, planes); w32(s + at + 4, n); wf(s + 16, 0); if (kind == 9) w32(s + 16, 0x3D000000); break; }
        }
    }
    u32 pick_convex() { u32 k; do k = 3 + r.n(7); while (!(kinds >> k & 1)); return k; }
    u32 shape(u32 depth) { // a whole shape in the game's memory
        const u32 s = room(256, 16); fill(s, depth); return s; }
    void fill(u32 s, u32 depth) {
        u32 k; do k = r.n(40) < 22 ? pick_convex() : 10 + r.n(5); while (k == 12 || !(kinds >> k & 1) || (depth > 1 && k > 9)); if (!r.n(300)) { w32(s + 12, r.n(2) ? 15 : r.n(3)); return; }
        w32(s + 8, r.u()); w32(s + 12, k);
        if (k < 10) convex(s, k);
        else if (k == 10) list(s, depth);
        else if (k == 11) mopp(s, depth);
        else { const u32 at = k == 13 ? 48 : 96; if (k == 13) w3(s + 32, v3(1)); else { matrix(s + 32, 1, !r.n(5)); } if (r.n(2)) { w32(s + 28, 0); convex(s + at, pick_convex()); } else { u32 c = room(256); u32 kk = pick_convex(); convex(c, kk); w32(s + 24, c); w32(s + 28, 144); } }
    }
    void list(u32 s, u32 depth) { const u32 n = r.n(15) ? 1 + r.n(6) : 0, t = room(n * 16 + 16); w32(s + 12, 10); w32(s + 8, r.u()); for (u32 i = 0; i < n; i++) { const u32 c = shape(2); w32(t + i * 16, c); w32(t + i * 16 + 4, r.u()); w32(t + i * 16 + 8, 160); } w32(s + 24, t); w32(s + 28, n); lists = n; (void)depth; }
    u32 lists = 0;
    // a mesh, 192 bytes
    u32 parts, bits, each, subs, per_sub;
    void mesh(u32 s) {
        w32(s + 12, 15); w32(s + 8, r.u()); parts = r.n(3) ? 1 : 1 + r.n(4); bits = parts > 1 ? 2 + r.n(3) : r.n(3); each = 1 + r.n(700); const u32 corners = 8 + r.n(60), stride = r.n(2) ? 16 : r.n(2) ? 12 : 32; const u32 strip = r.n(3), named = r.n(4) ? 1 + r.n(2) : 0;
        w3(s + 0x60, r.n(2) ? V3{ 1, 1, 1 } : V3{ r.f(.5f, 1.5f), r.f(.5f, 1.5f), r.f(.5f, 1.5f) }); w8(s + 0x90, bits); w8(s + 0x91, strip == 1); w8(s + 0x92, stride); w32(s + 0x9C, parts); const bool wide = r.n(2); w8(s + 0x93, (strip == 1 ? 1 : 3) * (wide ? 4 : 2)); w8(s + 0x94, named);
        const u32 table = room(parts * 64 + 64, 64); w32(s + 0x98, table); const bool edges = r.n(2); if (edges) { const u32 e = room(each * 8 + 64); w32(s + 0xA8, e); w32(s + 0xAC, 5); } w8(s + 0xB4, 1); w32(s + 0xB8, r.u());
        for (u32 k = 0; k < parts; k++) { const u32 p = parts == 1 ? s + 0x20 : table + k * 64, v = room(corners * stride + 32), i = room((each + 4) * 12 + 16); w8(p + 8, wide ? 2 : 1); w8(p + 9, named == 1 ? 1 : 2); w8(p + 10, r.n(2)); w8(p + 11, !r.n(5)); w32(p + 12, v); w32(p + 16, corners); w32(p + 20, i); w32(p + 24, 0);
            w3(p + 32, v3(1)); const u32 nm = named ? room((each + 1) * named + 16) : 0; w32(p + 44, nm); for (u32 q = 0; q < (each + 1) * named; q++) w8(nm + q, r.u()); { float q[4], d = 0; for (float& x : q) x = r.f(-1, 1), d += x * x; d = 1 / std::sqrt(d); for (u32 x = 0; x < 4; x++) wf(p + 48 + x * 4, q[x] * d); }
            for (u32 q = 0; q < corners; q++) { V3 c = v3(3); if (!r.n(3)) c.z = (int)r.n(5) - 2.f; w3(v + q * stride, c); } for (u32 q = 0; q < (each + 4) * 3; q++) if (wide) w32(i + q * 4, r.n(corners)); else w16(i + q * 2, r.n(corners)); }
        subs = r.n(2) ? 1 + r.n(3) : 0; per_sub = 1 + r.n(5); if (subs) { const u32 t = room(subs * 128, 128); w32(s + 0xA0, t); for (u32 k = 0; k < subs; k++) { const u32 p = t + k * 128, c = room(per_sub * 4 + 16); w32(p + 8, c); w8(p + 16, r.n(4) != 0); w8(p + 17, r.n(4) != 0); matrix(p + 32, 1, !r.n(5)); wf(p + 92, r.f()); for (u32 q = 0; q < per_sub; q++) { const u32 ch = room(256); convex(ch, pick_convex()); w32(c + q * 4, ch); } } }
    }
    u32 name() { if (lists) return r.n(lists); if (subs && !r.n(3)) return 0x80000000 | (bits ? r.n(std::min(subs, 1u << bits >> 0)) << (32 - bits) & 0x7FFFFFFF : 0) | r.n(per_sub); return (parts > 1 ? r.n(std::min(parts, 1u << (bits - 1))) << (32 - bits) : 0) | r.n(each); }
    // byte code: pieces of 512 bytes, each with a part of the tree
    std::vector<std::vector<u8>> pieces; bool marked; u32 most_deep = getenv("KZ_MUT_DEEP") ? atoi(getenv("KZ_MUT_DEEP")) : 9;
    void leaf(std::vector<u8>& o, u32 names, u32 piece) {
        u32 n = name(); if (marked) { if (piece && (lists || (n & 0x8000FF00))) { o.push_back(0); return; } if (piece << 8 >= each) { o.push_back(0); return; } } const u32 v = n - names; if (v < 32) o.push_back(48 + v); else if (v < 256 && r.n(3)) { o.push_back(80); o.push_back(v); } else if (v < 65536 && r.n(3)) { o.push_back(81); o.push_back(v >> 8); o.push_back(v); } else if (v < 1 << 24 && r.n(3)) { o.push_back(82); o.push_back(v >> 16); o.push_back(v >> 8); o.push_back(v); } else { o.push_back(83); for (int k = 24; k >= 0; k -= 8) o.push_back((u8)(v >> k)); } }
    std::vector<u8> code(int room_, u32 depth, u32 names, u32 piece) {
        std::vector<u8> o; const auto byte = [&](u32 v) { o.push_back((u8)v); };
        for (;;) { if (room_ < 40 || depth > most_deep || !r.n(12)) { if (!r.n(14)) byte(0); else leaf(o, names, piece); return o; }
            const u32 k = r.n(30);
            if (k == 0) { byte(1 + r.n(4)); const u32 d = o.back(); for (u32 i = 0; i < 3; i++) byte(r.n(256 - (256 >> d) + 1)); room_ -= 4; continue; }
            if (k == 1) { const u32 a = r.n(100); byte(9); byte(a); names += a; room_ -= 2; continue; } if (k == 2) { const u32 a = r.n(1000); byte(10); byte(a >> 8); byte(a); names += a; room_ -= 3; continue; } if (k == 3) { names = r.u(); byte(11); for (int q = 24; q >= 0; q -= 8) byte(names >> q); room_ -= 5; continue; }
            if (k == 4) { byte(96 + r.n(4)); byte(r.u()); room_ -= 2; continue; } if (k == 5) { byte(100 + r.n(4)); byte(r.u()); byte(r.u()); room_ -= 3; continue; } if (k == 6) { byte(r.n(2) ? 13 : 104 + r.n(4)); for (int q = 0; q < 4; q++) byte(r.u()); room_ -= 5; continue; }
            if (k == 7) { const u32 a = r.n(6), op = 5 + r.n(3); byte(op); if (op == 7) byte(0); if (op >= 6) byte(0); byte(a); for (u32 q = 0; q < a; q++) byte(r.u()); room_ -= 12; continue; }
            if (k == 8 && pieces.size() < 6) { const u32 at = (u32)pieces.size(); pieces.push_back({}); auto c = code(500, depth + 1, names, at); pieces[at] = c; byte(12); byte(at >> 8); byte(at); return o; }
            if (k < 12) { byte(38 + r.n(3)); u32 a = r.n(200), b = r.n(256); if (a > b && r.n(8)) std::swap(a, b); byte(a); byte(b); room_ -= 3; continue; }
            if (k == 12) { byte(41 + r.n(3)); u32 a = r.n(200 << 16), b = r.n(256 << 16); if (a > b) std::swap(a, b); for (u32 v : { a, b }) { byte(v >> 16); byte(v >> 8); byte(v); } room_ -= 7; continue; }
            const u32 kind = r.n(10); u32 a = r.n(256), b = r.n(256); if (a < b && r.n(6)) std::swap(a, b);
            if (kind < 7) { const u32 op = 16 + (r.n(2) ? r.n(3) : r.n(13)); auto one = code(std::min((room_ - 4) / 2, 250), depth + 1, names, piece); if (one.size() > 255) { byte(0); return o; } auto two = code(room_ - 4 - (int)one.size(), depth + 1, names, piece); byte(op); byte(a); byte(b); byte((u32)one.size()); o.insert(o.end(), one.begin(), one.end()); o.insert(o.end(), two.begin(), two.end()); return o; }
            if (kind < 9) { auto one = code(std::min((room_ - 3) / 2, 250), depth + 1, names, piece); if (one.size() > 255) { byte(0); return o; } auto two = code(room_ - 3 - (int)one.size(), depth + 1, names, piece); byte(32 + r.n(3)); byte(a); byte((u32)one.size()); o.insert(o.end(), one.begin(), one.end()); o.insert(o.end(), two.begin(), two.end()); return o; }
            auto one = code((room_ - 7) / 2, depth + 1, names, piece), two = code(room_ - 7 - (int)one.size(), depth + 1, names, piece); byte(35 + r.n(3)); byte(a); byte(b); const bool turn = r.n(2); const u32 f = turn ? (u32)two.size() : 0, s = turn ? 0 : (u32)one.size(); byte(f >> 8); byte(f); byte(s >> 8); byte(s); if (turn) std::swap(one, two); o.insert(o.end(), one.begin(), one.end()); o.insert(o.end(), two.begin(), two.end()); return o;
        }
    }
    void mopp(u32 s, u32 depth) {
        w32(s + 12, 11); w32(s + 8, r.u()); lists = 0; u32 child = s + 64; if (r.n(2)) { child = room(256); w32(s + 0x34, child); w32(s + 0x38, 0xC0); } if (!r.n(5)) do list(child, depth); while (!lists); else { mesh(child); lists = 0; }
        pieces.assign(1, {}); marked = !r.n(4); std::vector<u8> c = marked ? std::vector<u8>{ 13, 1, 2, 3, 4 } : std::vector<u8>{}; auto rest = code(490, 0, 0, 0); c.insert(c.end(), rest.begin(), rest.end()); if (!marked && c[0] == 13) c.insert(c.begin(), { 5, 0 }); pieces[0] = c;
        const u32 ea = room((u32)pieces.size() * 512, 16); for (size_t k = 0; k < pieces.size(); k++) { if (pieces[k].size() > 512) { fprintf(stderr, "piece too long: %zu\n", pieces[k].size()); exit(1); } for (size_t i = 0; i < pieces[k].size(); i++) w8(ea + (u32)(k * 512 + i), pieces[k][i]); }
        w32(s + 20, ea); w32(s + 24, (u32)pieces.size() * 512); const float half = r.f(3, 5); w3(s + 32, V3{ -half, -half, -half }); wf(s + 44, 65536.f * 254.f / (2 * half));
    }
    u32 things = 0, had_thing = 0; u32 info() { return r.n(3) ? r.n(32) : r.n(2) ? r.u() & 0x7FFFFF : (1 + r.n(2)) * 0x18000 | r.n(3) << 5 | r.n(3) << 10 | r.n(32); }
    u32 thing() { const u32 t = room(80), x = room(64); things++; w32(t, r.n(60) ? shape(0) : 0); w32(t + 8, x); w8(t + 17, !r.n(60)); w32(t + 28, info()); matrix(x, 1.5f, plain || !r.n(4)); return t; }
    void node(u32 at, u32 depth) {
        if (depth < 7 && r.n(10) < (depth ? 6u : 9u)) { const u32 c = room(16); const u32 a = r.n(65536), b = r.n(65536); w32(at, 0x80000000 | (c - at) | r.n(3)); if (r.n(6)) { w16(at + 4, std::min(a, b)); w16(at + 6, std::max(a, b)); } else { w16(at + 4, a); w16(at + 6, b); } node(c, depth + 1); node(c + 8, depth + 1); return; }
        if (!r.n(10)) { w32(at, 0x7FFFFFFF); return; } const u32 box = room(16); static const bool twice = getenv("KZ_TWICE"); const u32 it = twice && had_thing && r.n(2) ? had_thing : thing(); had_thing = it; w32(at, it); w32(at + 4, box - at); for (u32 i = 0; i < 3; i++) { if (r.n(3)) { w16(box + i * 2, 0); w16(box + 8 + i * 2, 65535); } else { w16(box + i * 2, r.n(45000)); w16(box + 8 + i * 2, 20000 + r.n(45536)); } }
    }
};
