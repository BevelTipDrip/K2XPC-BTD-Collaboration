// A small SPIR-V assembler: emits one module with one entry point. Types and constants are de-duplicated.
#pragma once
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <spirv/unified1/spirv.hpp>
#include <spirv/unified1/GLSL.std.450.h>

namespace spvb {
using Id = uint32_t;
using Words = std::vector<uint32_t>;

struct Builder {
    uint32_t next = 1;
    Words caps, deco, global, fn_vars, body, names;
    Words exec_modes, interface_ids;
    Id glsl = 0, main_fn = 0;
    std::map<Words, Id> dedup; std::map<Id, std::pair<Id, uint32_t>> known; // known: the type and bits of every scalar constant
    Id t_void, t_bool, t_f32, t_u32, t_i32;
    Id v_f[5]{}, v_u[5]{}, v_b[5]{};

    Id id() { return next++; }
    static void put(Words& w, spv::Op op, std::initializer_list<uint32_t> a, const Words& tail = {}) {
        w.push_back((uint32_t)(1 + a.size() + tail.size()) << 16 | op); w.insert(w.end(), a); w.insert(w.end(), tail.begin(), tail.end());
    }
    static Words str(const char* s) { Words r((strlen(s) + 4) / 4, 0); memcpy(r.data(), s, strlen(s)); return r; }

    Builder() {
        glsl = id(); main_fn = id(); cap(spv::CapabilityShader);
        t_void = uniq(spv::OpTypeVoid, {}); t_bool = uniq(spv::OpTypeBool, {}); t_f32 = uniq(spv::OpTypeFloat, { 32 });
        t_u32 = uniq(spv::OpTypeInt, { 32, 0 }); t_i32 = uniq(spv::OpTypeInt, { 32, 1 });
        v_f[1] = t_f32; v_u[1] = t_u32; v_b[1] = t_bool;
        for (uint32_t n = 2; n <= 4; n++) v_f[n] = uniq(spv::OpTypeVector, { t_f32, n });
        for (uint32_t n = 2; n <= 4; n++) v_u[n] = uniq(spv::OpTypeVector, { t_u32, n });
    }
    void cap(spv::Capability c) { for (size_t i = 0; i < caps.size(); i += 2) if (caps[i + 1] == (uint32_t)c) return; put(caps, spv::OpCapability, { (uint32_t)c }); }
    // type or other global with result id first
    Id uniq(spv::Op op, Words a) {
        Words k = a; k.insert(k.begin(), op); auto it = dedup.find(k); if (it != dedup.end()) return it->second;
        Id r = id(); put(global, op, { r }, a); return dedup[k] = r;
    }
    Id konst(Id type, uint32_t v) { Words k{ spv::OpConstant, type, v }; auto it = dedup.find(k); if (it != dedup.end()) return it->second; Id r = id(); put(global, spv::OpConstant, { type, r, v }); known[r] = { type, v }; return dedup[k] = r; }
    Id f(float v) { return konst(t_f32, std::bit_cast<uint32_t>(v)); }
    Id u(uint32_t v) { return konst(t_u32, v); }
    Id i(int32_t v) { return konst(t_i32, (uint32_t)v); }
    Id boolean(bool v) { uint32_t o = v ? spv::OpConstantTrue : spv::OpConstantFalse; Words k{ o, t_bool }; auto it = dedup.find(k); if (it != dedup.end()) return it->second; Id r = id(); put(global, (spv::Op)o, { t_bool, r }); return dedup[k] = r; }
    Id composite_const(Id type, Words parts) { Words k = parts; k.insert(k.begin(), { (uint32_t)spv::OpConstantComposite, type }); auto it = dedup.find(k); if (it != dedup.end()) return it->second; Id r = id(); put(global, spv::OpConstantComposite, { type, r }, parts); return dedup[k] = r; }
    Id ptr(spv::StorageClass c, Id t) { return uniq(spv::OpTypePointer, { (uint32_t)c, t }); }
    Id global_var(spv::StorageClass c, Id t) { Id p = ptr(c, t), r = id(); put(global, spv::OpVariable, { p, r, (uint32_t)c }); if (c == spv::StorageClassInput || c == spv::StorageClassOutput) interface_ids.push_back(r); return r; }
    Id local_var(Id t, Id init) { Id p = ptr(spv::StorageClassFunction, t), r = id(); put(fn_vars, spv::OpVariable, { p, r, (uint32_t)spv::StorageClassFunction, init }); return r; }
    Id raw_type(spv::Op op, Words a) { Id r = id(); put(global, op, { r }, a); return r; } // not shared: carries its own decorations
    void dec(Id t, spv::Decoration d, Words v = {}) { put(deco, spv::OpDecorate, { t, (uint32_t)d }, v); }
    void mdec(Id t, uint32_t m, spv::Decoration d, Words v = {}) { put(deco, spv::OpMemberDecorate, { t, m, (uint32_t)d }, v); }

    Id op(spv::Op o, Id type, std::initializer_list<uint32_t> a, const Words& tail = {}) { Id r = id(); body.push_back((uint32_t)(3 + a.size() + tail.size()) << 16 | o); body.push_back(type); body.push_back(r); body.insert(body.end(), a); body.insert(body.end(), tail.begin(), tail.end()); return r; }
    void stmt(spv::Op o, std::initializer_list<uint32_t> a, const Words& tail = {}) { put(body, o, a, tail); }
    Id ext(GLSLstd450 e, Id type, std::initializer_list<uint32_t> a) { Id r = id(); body.push_back((uint32_t)(5 + a.size()) << 16 | spv::OpExtInst); body.insert(body.end(), { type, r, glsl, (uint32_t)e }); body.insert(body.end(), a); return r; }
    Id load(Id type, Id p) { return op(spv::OpLoad, type, { p }); }
    void store(Id p, Id v) { stmt(spv::OpStore, { p, v }); }
    Id chain(spv::StorageClass c, Id elem, Id base, Words idx) { return op(spv::OpAccessChain, ptr(c, elem), { base }, idx); }
    Id extract(Id type, Id v, uint32_t n) { return op(spv::OpCompositeExtract, type, { v, n }); }
    void label(Id l) { stmt(spv::OpLabel, { l }); }

    // an interface block holding one struct
    Id block(spv::StorageClass c, const Words& members, const Words& offsets, uint32_t set, uint32_t binding, bool readonly = false) {
        Id s = raw_type(spv::OpTypeStruct, members); dec(s, spv::DecorationBlock);
        for (uint32_t k = 0; k < offsets.size(); k++) { mdec(s, k, spv::DecorationOffset, { offsets[k] }); if (readonly) mdec(s, k, spv::DecorationNonWritable); }
        Id v = global_var(c, s); dec(v, spv::DecorationDescriptorSet, { set }); dec(v, spv::DecorationBinding, { binding }); return v;
    }
    Id array(Id elem, uint32_t n, uint32_t stride) { Id r = raw_type(spv::OpTypeArray, { elem, u(n) }); dec(r, spv::DecorationArrayStride, { stride }); return r; }
    Id rt_array(Id elem, uint32_t stride) { Id r = raw_type(spv::OpTypeRuntimeArray, { elem }); dec(r, spv::DecorationArrayStride, { stride }); return r; }

    Words finish(spv::ExecutionModel model) {
        Id fty = uniq(spv::OpTypeFunction, { t_void }); Words m{ spv::MagicNumber, 0x00010300, 0, 0, 0 };
        auto add = [&](const Words& w) { m.insert(m.end(), w.begin(), w.end()); };
        add(caps); put(m, spv::OpExtInstImport, { glsl }, str("GLSL.std.450")); put(m, spv::OpMemoryModel, { spv::AddressingModelLogical, spv::MemoryModelGLSL450 });
        Words tail = str("main"); tail.insert(tail.end(), interface_ids.begin(), interface_ids.end()); put(m, spv::OpEntryPoint, { (uint32_t)model, main_fn }, tail);
        add(exec_modes); add(deco); add(global);
        put(m, spv::OpFunction, { t_void, main_fn, spv::FunctionControlMaskNone, fty }); put(m, spv::OpLabel, { id() });
        add(fn_vars); add(body); put(m, spv::OpReturn, {}); put(m, spv::OpFunctionEnd, {}); m[3] = next; return m;
    }
};
}
