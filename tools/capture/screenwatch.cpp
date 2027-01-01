// screenwatch.exe OUT SECONDS: watches the main monitor from outside (Desktop Duplication): for every new picture its time (LastPresentTime, QPC in ns) and the brightness of 64 x 4 fields of a strip in the middle of the screen. Written 2027-01-01 to check
// from the picture itself when a turn of the view is seen, for any version of the game. OUT: rows of i64 ns, i64 pictures put together in this one, 256 floats.
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_5.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "user32.lib")
int main(int argc, char** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); IDXGIFactory1* f; CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f); IDXGIAdapter1* a = nullptr; IDXGIOutput* o = nullptr; DXGI_OUTPUT_DESC d{};
    for (UINT i = 0; !o && f->EnumAdapters1(i, &a) == S_OK; i++) for (UINT j = 0; a->EnumOutputs(j, &o) == S_OK; j++) { o->GetDesc(&d); if (d.DesktopCoordinates.left == 0 && d.DesktopCoordinates.top == 0) break; o = nullptr; }
    if (!o) return puts("no monitor"), 1; ID3D11Device* dev; ID3D11DeviceContext* ctx; if (D3D11CreateDevice(a, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx)) return puts("no device"), 1;
    IDXGIOutput5* o5; o->QueryInterface(&o5); IDXGIOutputDuplication* dup = nullptr; const DXGI_FORMAT want[] = { DXGI_FORMAT_B8G8R8A8_UNORM }; LARGE_INTEGER q; QueryPerformanceFrequency(&q); const double ns = 1e9 / q.QuadPart; QueryPerformanceCounter(&q); const double end = q.QuadPart * ns + atof(argv[2]) * 1e9;
    FILE* out = fopen(argv[1], "wb"); static char room[1 << 25]; setvbuf(out, room, _IOFBF, sizeof room); ID3D11Texture2D* st = nullptr; UINT W = 0, H = 0; unsigned n = 0, lost = 0; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    for (;;) {
        QueryPerformanceCounter(&q); if (q.QuadPart * ns > end) break;
        if (!dup) { const HRESULT r = o5->DuplicateOutput1(dev, 0, 1, want, &dup); if (r) { if (!lost++) { DXGI_ADAPTER_DESC1 ad; a->GetDesc1(&ad); printf("DuplicateOutput1 %08lX on %ls, %ls\n", r, ad.Description, d.DeviceName); IDXGIOutput1* o1; o->QueryInterface(&o1); printf("DuplicateOutput %08lX\n", o1->DuplicateOutput(dev, &dup)); if (dup) { puts("the older way works"); continue; } } dup = nullptr; Sleep(50); continue; } }
        DXGI_OUTDUPL_FRAME_INFO i; IDXGIResource* res = nullptr; const HRESULT r = dup->AcquireNextFrame(50, &i, &res); if (r == DXGI_ERROR_WAIT_TIMEOUT) continue; if (r) { dup->Release(); dup = nullptr; lost++; continue; }
        if (i.LastPresentTime.QuadPart) { ID3D11Texture2D* t; res->QueryInterface(&t); D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); const UINT h = 256, w = td.Width / 2 / 64 * 64;
            if (!st || W != td.Width || H != td.Height) { if (st) st->Release(); W = td.Width; H = td.Height; D3D11_TEXTURE2D_DESC s = td; s.Width = w; s.Height = h; s.Usage = D3D11_USAGE_STAGING; s.BindFlags = 0; s.CPUAccessFlags = D3D11_CPU_ACCESS_READ; s.MiscFlags = 0; s.MipLevels = s.ArraySize = 1; dev->CreateTexture2D(&s, nullptr, &st); }
            const D3D11_BOX b{ W / 4, H / 3, 0, W / 4 + w, H / 3 + h, 1 }; ctx->CopySubresourceRegion(st, 0, 0, 0, 0, t, 0, &b); D3D11_MAPPED_SUBRESOURCE m; if (!ctx->Map(st, 0, D3D11_MAP_READ, 0, &m)) {
                float v[256]; for (UINT y = 0; y < 4; y++) for (UINT x = 0; x < 64; x++) { unsigned s = 0, c = 0; for (UINT yy = y * 64; yy < y * 64 + 64; yy += 4) { const BYTE* p = (BYTE*)m.pData + yy * m.RowPitch; for (UINT xx = x * (w / 64); xx < (x + 1) * (w / 64); xx += 2) { const BYTE* z = p + xx * 4; s += z[0] + 2 * z[1] + z[2]; c++; } } v[y * 64 + x] = (float)s / c; }
                ctx->Unmap(st, 0); const long long at = (long long)(i.LastPresentTime.QuadPart * ns), k = i.AccumulatedFrames; fwrite(&at, 8, 1, out); fwrite(&k, 8, 1, out); fwrite(v, 4, 256, out); n++; }
            t->Release(); }
        if (res) res->Release(); dup->ReleaseFrame();
    }
    fclose(out); printf("%u pictures, %u x %u, began anew %u times\n", n, W, H, lost); return 0;
}
