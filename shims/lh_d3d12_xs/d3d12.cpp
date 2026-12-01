// lh_d3d12_xs - replacement for the Xbox Series Direct3D 12 runtime (d3d12_xs.dll).
//
// The game imports three functions (call sites in game_scarlett_master.exe 1.0.2.1):
//   D3D12ConfigureVirtualMemoryX(config*)      game+0x1e1cfe0, early in graphics memory setup;
//                                              the game int3s (asserts) if it fails.
//   D3D12XboxCreateDevice(adapter, params*, riid, device**)
//                                              game+0x24785b7, adapter = NULL; fails -> error path.
//   D3D12SerializeVersionedRootSignature(desc*, blob**, errorBlob**)
//                                              same public signature as on PC (learn.microsoft.com).
//
// Stage 1 (now): serialization forwards to the PC d3d12.dll; the virtual-memory call succeeds
// and logs its config; device creation hands back a probe so the first device methods the game
// uses are logged. Stage 2: a real ID3D12Device wrapper over the PC runtime.
#include "stub_runtime.h"
#include "probe.h"

namespace {

void log_guid(const char* what, const void* p) {
    if (!p) {
        lh::log("  %s: (null)", what);
        return;
    }
    auto g = (const uint8_t*)p;
    lh::log("  %s: {%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", what, *(const unsigned long*)g,
            *(const unsigned short*)(g + 4), *(const unsigned short*)(g + 6), g[8], g[9], g[10], g[11], g[12], g[13],
            g[14], g[15]);
}

void log_dwords(const char* what, const void* p, int count) {
    if (!p) return;
    auto d = (const uint32_t*)p;
    char line[512];
    int n = _snprintf_s(line, sizeof(line), _TRUNCATE, "  %s:", what);
    for (int i = 0; i < count && n > 0 && n < (int)sizeof(line) - 12; i++)
        n += _snprintf_s(line + n, sizeof(line) - n, _TRUNCATE, " %08x", d[i]);
    lh::log("%s", line);
}

HMODULE pc_d3d12() {
    static HMODULE m = [] {
        wchar_t path[MAX_PATH];
        GetSystemDirectoryW(path, MAX_PATH);
        wcscat_s(path, L"\\d3d12.dll");
        HMODULE h = LoadLibraryW(path);
        if (!h) lh::log("d3d12: could not load %ls (error %lu)", path, GetLastError());
        return h;
    }();
    return m;
}

}  // namespace

LH_EXPORT(lh_D3D12ConfigureVirtualMemoryX, "D3D12ConfigureVirtualMemoryX")
extern "C" HRESULT WINAPI lh_D3D12ConfigureVirtualMemoryX(const void* config) {
    // The game zeroes a 32-byte structure and fills in a count at +4 before this call. On PC the
    // GPU shares our process address space through the D3D12 runtime, so there is nothing to
    // reserve up front; record what was asked for.
    lh::log("D3D12ConfigureVirtualMemoryX -> S_OK");
    log_dwords("config", config, 8);
    return S_OK;
}

LH_EXPORT(lh_D3D12SerializeVersionedRootSignature, "D3D12SerializeVersionedRootSignature")
extern "C" HRESULT WINAPI lh_D3D12SerializeVersionedRootSignature(const void* desc, void** blob, void** errorBlob) {
    typedef HRESULT(WINAPI * Fn)(const void*, void**, void**);
    static Fn real = pc_d3d12() ? (Fn)GetProcAddress(pc_d3d12(), "D3D12SerializeVersionedRootSignature") : nullptr;
    if (!real) return E_NOTIMPL;
    HRESULT hr = real(desc, blob, errorBlob);
    if (FAILED(hr)) {
        lh::log("D3D12SerializeVersionedRootSignature failed 0x%08lX", (unsigned long)hr);
        if (errorBlob && *errorBlob) {
            // ID3DBlob: vtable slot 3 = GetBufferPointer
            auto vt = *(void***)*errorBlob;
            auto text = ((const char* (WINAPI*)(void*))vt[3])(*errorBlob);
            if (text) lh::log("  %s", text);
        }
    }
    return hr;
}

LH_EXPORT(lh_D3D12XboxCreateDevice, "D3D12XboxCreateDevice")
extern "C" HRESULT WINAPI lh_D3D12XboxCreateDevice(void* adapter, const void* params, const void* riid, void** device) {
    lh::log("D3D12XboxCreateDevice(adapter %p)", adapter);
    log_dwords("params", params, 16);
    log_guid("riid", riid);
    if (!device) return S_FALSE;  // "could a device be created?" -> yes
    *device = lh::make_probe("ID3D12Device (Xbox)");
    return *device ? S_OK : E_OUTOFMEMORY;
}
