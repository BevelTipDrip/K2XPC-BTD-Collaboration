# Killzone 2 graphics notes

Status: no port frame exists yet. Everything here comes from the shipped files and the videos.
**[C]** = confirmed in shipped code or data, or measured. **[I]** = inferred.

## 1. Tools
    python port/tools/psarc/psarc.py ARCHIVE info | list [GLOB] | cat PATH | extract OUTDIR GLOB...
    python port/tools/shaders/extract.py ARCHIVE EBOOT.elf port/gamedata/shaders/shaders.pkl
    python port/tools/shaders/translate.py port/gamedata/shaders/shaders.pkl all port/gamedata/shaders/out --val
    python port/tools/shaders/translate.py port/gamedata/shaders/shaders.pkl show SHA1PREFIX asm|glsl
    python port/reference/make_reference.py
- data_ps3.psarc: 3950 files (1891 .jsp, 1842 .core), 19.7 GB unpacked, 10.3 GB without repeats: 506 names exist twice,
  as `lumps` and `Lumps`, pointing at the same data. The entry hash is the MD5 of the upper-cased path.
- Extraction rejects absolute paths, `..`, drive letters, streams and device names, and stops at 1 GiB by default.
- `.core` files are `RTTIBin<1.58>` object dumps. Only the string table and the shader blobs are parsed; the objects are not.

## 2. Shader container [C]
Every RSX program is a `SHO` v8 blob (layout in `tools/shaders/sho.py`). No vertex program was found outside one.

| | Vertex | Fragment | Total |
|---|---|---|---|
| Occurrences | | | 36,289 |
| Unique blobs | 905 | 2,724 | 3,629 |
| Unique ignoring patched constants | 687 (code only) | 2,701 | |
| Longest program (instructions) | 158 | 279 | |

- 24 of the 3,629 exist only in EBOOT.elf (31 blobs there: text, blur kernels, blits). The v1.29 EBOOT has the same 31.
- Parameter names are stored as CRC-32 without the final inversion. 151 of 167 are recovered, e.g. `inVU.mModelViewProj`.
- 85 engine shaders have names (`shaders.engine.json`), e.g. `postMotionBlurShader`.

## 3. Translation
Result: **905/905 vertex and 2,724/2,724 fragment programs compile to SPIR-V and pass spirv-val.** No opcode used by the
game is unhandled. This proves they are valid, **not that they compute the right values**: none has been run on a GPU.

Independent checks that the decoding is right [C]:
- vertex inputs and outputs derived from the code equal the masks stored in the blob for 905/905 programs
- every patched quad is an inline constant of the instruction before it (2,724/2,724)
- engine shaders read as sensible code (section 4)

Not implemented, and not used by the shipped programs: CAL, RET, BEM family, TIMESWTEX, indexed inputs, vertex texture
fetch, and vertex branches. They raise an error. LOOP/IFE and indexed vertex constants are translated but untested,
because no shipped program uses them.

Findings that matter for correctness:
- **Half and full registers overlap** (H2n, H2n+1 are the two halves of Rn). 1,939 programs rely on it: the G-buffer
  writes a normal as two halves and reads the same bits back as four bytes. Treating them as separate is wrong.
- **Bit 31 of source 2 skips perspective division** (value is attribute/w). 2,343 programs use it, in
  15,501 of 15,586 places directly in a normalise or a divide by w (where the factor cancels), so it is translated as `attribute * gl_FragCoord.w`.
- TEX9 shares vertex output 6 with the point size.
- A fragment program may read an attribute its vertex program never writes. Vulkan needs an output, so pass the fragment
  inputs to `rsx_vp.glsl(reads=...)`. Found in 1 of the 2,966 shipped pairs.

### Patched fragment constants without recompiling
The engine overwrites 16-byte constants inside the microcode. Each 32-bit word has its 16-bit halves swapped.
1. The blob lists exactly which quads are patched, per parameter row. Those become `fc[n]` in a uniform buffer, with n
   counting patched quads in ascending order. Other constants stay literals. Median 6, at most 66 vec4.
2. The pipeline key is the hash of the microcode with the patched quads zeroed, so values never cause a compile.
3. At each draw, read the program address from SET_SHADER_PROGRAM, copy the patched quads, un-swap the halves, and put
   them in a ring buffer. A program already known at that address only needs the quads re-read.
4. A program with an unknown hash should put *all* its inline constants in the buffer, and be logged.

Other pipeline state must be in the key: sampler dimension (2D, cube, shadow) is texture state and is not in the
microcode. Offline it is guessed from the name; **the runtime must take it from the bound texture**.

Assumptions to test on real output: `0 * x = 0` in vertex programs, RSQ/LG2 of negative values using |x|, rounding to
fp16 when writing half registers. The first and last are specialization constants.

## 4. Renderer map
Deferred, 1280x720, 2 samples per pixel. G-buffer read back from the shaders [C]:

| Output | Sampler unit | Contents |
|---|---|---|
| 0 | 12 Albedo | rgb albedo, a = sun visibility (the sun stencil pass drops a <= 0.004) |
| 1 | 13 Lighting | rgb light accumulated so far, stored as a square root; a = a luminance used later |
| 2 | 11 Normal | view-space normal x, y as two fp16 values in one 32-bit pixel; z is rebuilt |
| 3 | 10 Attributes | xy motion vector (centre 0.498), z specular intensity, w log2(specular power) / 10.5 |
| depth | 9 Depth | 24-bit depth read as three 8-bit channels and rebuilt |

[C] 2,090 material programs write all four outputs including motion vectors. Lighting shaders read two positions per pixel (`TEX0.xy`, `TEX0.zw`)
and combine them. [I] The targets are A8R8G8B8 with Z24S8; the swizzles and packing only make sense that way.

Passes [C from names and code; order is I]:
1. Depth pass, then `Deferred.Pass1_1..14` fill the G-buffer, including light probes and reflection cube maps
2. Decals (`decal_preprocess_pass` divides lighting by albedo)
3. `Gfx.PB.ShadowMap`, then the sun (`InfiniteLightDeferredCascadeShadowShader_*`: 0 to 12 filter taps, each also as
   `_FakeMSAA`, plus a stencil pass), then spot and omni lights (0 to 12 taps, with and without projector or specular)
4. `Deferred.PostDeferred` forward pass at full, half and quarter resolution. Half resolution is put back with a
   depth-aware upsample (`forwardRendererComposite`)
5. `quincunxResolve`: a plain texture fetch, so [I] the resolve happens in the RSX **quincunx texture filter**
   (EBOOT.elf has a `Quincunx` filter mode)
6. Post: depth resolve to 8 bits (distance/1024), SSAO, motion blur (8 taps), depth of field (9 taps), bloom
   (5 levels), lens reflections, vignette, film grain, colorize (lookup by depth and channel), compose

SPU work:
- [C] Post effects exist twice: as RSX shaders and as SPU jobs (`Gfx.Post.*`: MotionBlur, DepthOfField, Bloom, ILR, Vignette,
  GrainWeight, blurs). `postSPUComposeShader` adds the SPU result to the frame. Which set v1.00 runs is not yet known. [I] SPU.
- [I] `DeferredRenderingLightsSPU` (job `Gfx.PB.Lights`) and the other `Gfx.PB.*` jobs **build RSX command buffers**; they
  do not shade pixels. Complete RSX programs exist for every light type. ARCHITECTURE.md says part of the lighting runs on
  SPU; that needs checking in the SPU code.

## 5. Vulkan consequences
- Normals: view the B8G8R8A8 image as R16G16_SFLOAT (mutable format). No copy or conversion pass.
- Depth read as colour cannot be aliased in Vulkan. Fetch the depth aspect and produce the three bytes in the shader.
  AMD has no D24 format, so use D32F there and quantise to 24 bits, otherwise positions and shadows drift.
- The two samples are addressed as separate texels, so the surface's sample positions and layout must be reproduced.
- The quincunx filter needs its own resolve shader.
- SPU post effects read and write RSX surfaces in guest memory. These copies must really happen in both directions.

## 6. Reference video
### KILLZONE2_PS3.mp4: main reference (checked 2026-12-14)
| Measured | Result |
|---|---|
| Format | H.264 1920x1080 at 60 fps, about 5 Mbit/s, 240 min, luma reaches 0 and 255 |
| Cadence | 30 fps content doubled, in nearly all of 24 windows sampled, with occasional dropped frames |
| Effects | motion blur, depth of field on weapon sights, and glow are clearly visible |
| Emulator signs | none found. 5,672 samples, one every 2.5 s, scanned for fixed overlays; the top 12 hits top right and bottom left and the two strongest top left were viewed and are all game HUD, subtitles or the loading screen |
| Overlays | "MKIceAndFire" watermark at the bottom right, over the ammunition counter: mask it. Channel graphics in the first seconds and at the end |

Verdict: consistent with a PS3 capture, **not proven**. The detector scored known pop-ups in the other video at 800 to 3,900
but missed two of them, and no PS3 trophy notification was seen, which would have settled it. Heavy compression: do not use it for
grain, noise or antialiasing. The 1080p picture shows no clear detail beyond 720p. No main menu in the samples.

### KILLZONE2.MP4: secondary
**KILLZONE2.MP4 is not PS3 output. It is a capture of an emulator (RPCS3).** [C] "Compiling shaders" spinner at 1868, 4497,
7680, 7819, 7957 s and others; emulator-style trophy pop-ups at 10033 and 16536 s. [I] That it is RPCS3 specifically.

| Measured | Result |
|---|---|
| Frame cadence, 50 windows of 150 frames | 60 fps target with isolated repeated frames: 0 to 38% repeats, so about 37 to 60 new frames per second. Not 30 doubled, no sign of interpolation. One window (16399 s, ending cutscene) is exactly 30 doubled |
| Format | H.264 1280x720, about 3.3 Mbit/s video, luma 16 to 234 (limited range), no letterbox |
| Overlays | "DRAKULIS CINEMATIC GAMING" at the top right, about x 1125 to 1280, y 0 to 30: mask it |
| Content | Campaign from the first cutscene to the credits. No main menu or multiplayer in 120 evenly spaced samples plus the first and last minutes |
| Post effects | No motion blur in the fastest frames inspected (6 frames, estimated 69 to 127 px per frame); no visible bloom or depth of field |

**Better reference: the attract movies on the game disc** (`USRDIR/MOVIES/AttractMovie2..5`), 1280x720, 29.97 fps, about
20 Mbit/s, showing strong bloom, motion blur and near blur. [I] They are developer captures of the real renderer; they may
predate the final build. In matching scenes the bright end is higher than in the MP4 (99th percentile, brightest channel:
turret 252 against 232, exoskeleton 237 against 192) and fine contrast is 3 to 4 times lower.

| Use | MP4 | Attract movies |
|---|---|---|
| Geometry, layout, materials, HUD, light placement | yes | yes, but few scenes |
| Overall colour grade | with care | preferred |
| Bloom, motion blur, depth of field, exposure of highlights | **no** | yes |
| Antialiasing, noise, grain | no | weak |
| Timing at 30 fps | no | yes |

`port/reference/` holds 41 MP4 frames and 12 disc frames, with timestamps in `index.json` and two contact sheets.
A small white dot grid at 2421, 4774 and 9203 s looks like an emulator fault; do not copy it without other evidence.

## 7. Open items
1. Run translated programs on a GPU against a reference evaluator
2. Confirm surface formats, sample layout and gamma state from the first real RSX command stream
3. Decide RSX or SPU for each post effect from the running code
4. Parse material render state (blend, cull, texture types); not needed at runtime, useful for building pipelines ahead of time
5. A real PS3 capture, especially of the menu

## 8. Switching single post effects off (findings; done since in our own shaders, see POST.md)
The engine has no switches. Its post-effect graph (sub_53D8B0, rebuilt with each resolution) always links every job: DepthToFuzzy 53D750, MotionBlur 53D638, DepthOfField 53D518,
BloomCapture 53D3F0, BloomIntegrate 53D1D8, Vignette 53D0D0, ILR 53CFD8, GrainWeight 53C9E0; the jobs' table entries are at 11C2550 + 16 per job (registration 53FED8).
- Data: zones have PostProcessSettings (+170), pointing to Colorize, Grain (+14 Strength), Blur, Bloom and DepthOfField resources (class tables FA0C94 grain, FA0CDC bloom,
  FA0D24 depth of field, FA0D6C blur, FA0DB4 the set; field records at F17858-F17B10). Corinth Sands has none of them in memory: the code's defaults apply there.
  Cameras (F61B84) have their own depth of field at +84..+98, the camera entity a copy at +13C..+150.
- The last GPU draw of a frame (fragment program in the command buffer, e.g. 203DC100) adds to the SPU result (640x360, unit 1): lens reflections from a 160x90 image (unit 0)
  times a constant tint, and film grain = (noise of unit 2 - 0.5) times that image's alpha. These two can be switched off there.
- Motion blur, depth of field, bloom and vignette are already in the SPU result; switching them off one by one needs the parameters inside those jobs.
