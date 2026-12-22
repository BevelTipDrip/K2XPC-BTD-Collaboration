# Post effects on the GPU
Code: `runtime/src/post.cpp` (takes the engine's graph), `runtime/src/gpu/post.cpp` (runs it), `runtime/src/gpu/glsl/post.comp` (the effects), `tests/post` (comparison), `tools/post` (how the formulas were found).

On the console the SPUs compute motion blur, depth of field, bloom, lens reflections, vignette and grain weight: 414 jobs, 14 ms of SPU time per frame, between the GPU's last picture and the flip.
The frame waited for that chain (GPU, copy to memory, jobs, copy back). It now runs as compute shaders: 0.12 ms on an RTX 3080, and nothing is copied to main memory.

## How it is connected
The engine keeps a graph of 53 nodes (PPU 54CE18 walks it once per frame). A node is a list of jobs, one per tile, for one SPU program; its command lists name the buffers, row by row, and the parameters. `post_parse`
reads a node back into one operation over the whole picture: input, output, row lengths, sizes, variant, parameters. Nothing is assumed about addresses or sizes. What is not understood leaves the whole
frame to the SPUs, as before (log: "post effects: left to the SPUs").

`post_run` works on one buffer that mirrors the memory the effects use (about 4 MB from 219C0000). The engine's addresses keep their meaning in it, so reuse of memory between stages needs no bookkeeping. Pictures drawn by
the RSX are copied in (640x360 colour, 320x180 depth, 320x180 velocity), the two results come out as textures (640x360 and 160x90) for the engine's own last draw. A barrier stands only before a step that touches what an
earlier one wrote. The job that lets the command queue go on is still the engine's.

The sizes are the console's at every resolution, so the effects look as they did there; the result is blended over the full-resolution picture by the engine's draw.

## POST RESOLUTION and switches (16 December 2026)
POST PROCESSING > RESOLUTION: ORIGINAL (everything above, bit for bit) or 1280x720, 1920x1080, 2560x1440, 3840x2160, never more than the picture itself (`post_scale` = lines / 360: 2, 3, 4, 6).
- **The pictures that go in** (`post_input`: 640x360 colour, 320x180 depth and velocity, drawn by the RSX into main memory) are surfaces of their own size, `Surface::own` times what the engine asked for, whatever
  the internal resolution is. The RSX's own draw fills them from the full picture, so at the size of the picture nothing is lost. (ORIGINAL draws them at the internal resolution and takes every n-th pixel.)
- **The graph** stays the engine's. At scale S each picture has S times the columns and rows; every address in the buffer is multiplied by S * S, which keeps apart what was apart (4 MB become 16, 36, 64, 144).
- **The shaders** (`constant_id 1`, only then other code): blurs draw the curve 1 6 15 20 15 6 1 through its points over S times the distance; motion blur reaches S times as far with 8 (S = 2) or 16 samples;
  depth of field has a finer grid where the disc is large; the reflections are worked out in the shader. So the effects keep their size and strength on the screen.
- **Large discs above scale 2** (`FAR_SOURCE`, `FAR_BLUR`): the colours are first averaged over 2 x 2 (at 4K 3 x 3) pixels with the weights of the disc, the disc is worked out on that picture, and pixels whose disc is
  larger than such a block take theirs from it. Near the edge of focus everything stays at full size. Without this a frame with the whole screen out of focus took 70 ms of GPU time at 4K.
- **The inputs stay on the GPU.** They used to be copied to main memory every frame: the SPUs read them while a level begins, and from then on they counted as pictures the game reads (`surfaces_flush_auto`). They
  are left out now while the effects run on the GPU, and the two pages they share with shader programs stay open (`for_post`, `own_pages`, `surface_gap`): each look at such a program had brought the picture back.
- GPU time in Corinth Sands at 2160p: ORIGINAL 0.12 ms, 1280x720 0.32, 1920x1080 0.85, 2560x1440 1.24, 3840x2160 3.15, and up to 1 ms more for drawing and copying the pictures.
- A frame whose inputs are not there in that size (the first one after a change) is made at the console's size.

**ASPECT RATIO** (21 December 2026): the pictures keep 640x360 pixels and their half sizes, so at 21:9 a pixel is a third wider than high. What reaches as far in every direction (the blurs of bloom, blur amount and
velocity, the disc of depth of field) reaches over fewer of them in that direction (`SHAPE`, `ROUND`, `constant_id 2`; at 16:9 none of it is compiled). The blur also makes up for the little that halving and doubling the
pictures spreads by itself. Motion blur, the reflections and the vignette are parts of the picture and right as they are. At ORIGINAL the console's pictures are too coarse for it (1.2 at 21:9, 1.4 at 32:9), so
with another shape than 16:9 ORIGINAL works at 1280x720. `post_tests --round FILE..` measures it: a round light, how far its glow reaches across and down.

Switches (`post_switch`, bits in post.h): MOTION BLUR off: that node only clears its picture. DEPTH OF FIELD off: the node is left out, motion blur's result stays. BLOOM and LENS REFLECTIONS meet where the
reflections are added to the integrated bloom: there one, the other or both are left out. FILM GRAIN off: the grain's weight is 0. COLOR GRADING and VIGNETTE are draws of the RSX (state.cpp): the first replaces the lit picture by
itself, graded by distance with a table of 64x64 (program FED13F696298E5AD); the second lays a picture of 256x256 over the frame after the effects, with the HUD's program, and is known by its contents.
Both were the same in all 18 recordings (every mission group). VIGNETTE off also draws the outermost ring of the blood 2% larger, because it does not reach the corners (STATUS.md, issue 57). `KZ_POST_HEIGHT`, `KZ_FX_OFF=BITS` override for tests.

## The effects (SPU program, operation)
| Program | What it does |
|---|---|
| wws21 | depth to blur amount: clamp(a * depth + b) * c |
| wws13, 14 | blur across, down: 1 6 15 20 15 6 1, divided by 64; variants gain 2 (blur amount) or count the outer six of alpha twice (velocity) |
| wws09 | twice as large, 3:1 between neighbours; copied, added, or laid over by alpha |
| wws08 | half as large. 64-bit pixels: not a square but four neighbours of one row, the odd columns from the row below. That is what the console's program does |
| wws19 | motion blur: 8 samples along the velocity, weighted by brightness (alpha says how far above white a pixel is) |
| wws20 | depth of field: up to 37 samples in a disc as large as the pixel is out of focus, weighted by brightness and by how far out of focus each one is |
| wws15 | what shines: brightness * scale + bias + 4 * alpha, times a curve over the depth; 12.4 fixed point |
| wws11, 16 | scale each level; sum up and go back to 8 bits |
| wws18 | vignette for the reflections: 1 - r^8 |
| wws17 | lens reflections: 8 copies scaled about the middle (-0.48 to 5), each with its tint |
| wws07 | grain weight: a curve over the brightness, into alpha |
| wws06 | clear |

The formulas come from `tools/post/spusym.py`: it runs an SPU program from a snapshot of its local store and keeps beside every value the expression that made it; asked for an output pixel, it prints the formula.

## Checks
- `tests/post` (`post_tests FILE..`) compares every stage with memory recorded from the running game (`KZ_POST_CAPTURE=FROM,STEP,COUNT`, `tools/bench/postcap.sh`): 40 frames, standing, turning, firing,
  walking and in a cut scene. All stages are exact except: motion blur 0.014 % of the values off by one (of 255), depth of field 0.03 %, vignette 0.004 %, grain weight 2.8 %. Final picture: 0.04 % off by one, none further.
  The differences are the SPU's estimate instructions and its rounding towards zero.
- `KZ_POST_CHECK=1` computes every frame both ways in the running game and compares (log: "post check"). `tools/bench/missions.py NAME MISSION SECTION KZ_POST_CHECK=1` plays a section: turning, aiming, firing, grenades,
  walking, dying.
- Where the two differ by more in the running game, the engine had changed a parameter while the SPUs were working (eye adaptation in a cut scene: 2 to 4 of 255). The GPU uses the values of the moment the frame was submitted.

`KZ_POST_GPU=0`: the SPUs do it, as before. While a capture is written (F9) they do it too, so that a capture holds what memory would hold.
