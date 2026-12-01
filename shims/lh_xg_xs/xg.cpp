// lh_xg_xs - replacement for xg_xs.dll, the Xbox "XG" texture layout library.
//
// XGSuggestSwizzleMode(desc, flags, &layout) -> HRESULT
//   From game+0x144eccaa9: the game builds a D3D12_RESOURCE_DESC and passes &desc.Layout as the
//   output; when it picks a mode itself it stores 0x100 | mode there (0x102, 0x10A seen), and it
//   asks XG only when its own choice is "auto" (0xFF). Lockhart answers 0x100 | 0: swizzle mode 0
//   is AMD's ADDR_SW_LINEAR, so textures the game lays out itself are plain row-major - the easiest
//   layout to hand to a PC GPU. The D3D12 layer turns any 0x1xx layout into the PC default.
#include "stub_runtime.h"
#include "probe.h"
#include <d3d12.h>
#include <cstring>

LH_EXPORT(lh_XGSuggestSwizzleMode, "XGSuggestSwizzleMode")
extern "C" long lh_XGSuggestSwizzleMode(const void* desc, uint32_t flags, uint32_t* layout) {
    if (layout) *layout = 0x100;  // linear
    static volatile LONG n = 0;
    if (InterlockedIncrement(&n) <= 5) lh::log("XGSuggestSwizzleMode(flags 0x%x) -> linear (0x100)", flags);
    (void)desc;
    return 0;  // S_OK
}

// ---------------------------------------------------------------------------------------------
// XGCreateTextureComputer(const D3D12_RESOURCE_DESC* desc, XGTextureAddressComputer** out)
//
// From game+0x1416f7100 (texture upload): the game creates a computer for a texture's desc, then
// for every subresource calls method slot 8 -
//   CopyIntoSubresource(void* textureMemory, UINT plane, UINT subresource, const void* src,
//                       UINT srcRowPitch, UINT srcDepthPitch)
// - and finally slot 1 (Release). So the computer decides how texels are laid out in the game's
// texture memory. Lockhart's layout is the PC "copyable footprint" layout of the same texture
// (linear rows, 256-byte aligned pitch, subresources one after another), computed by the D3D12
// layer (d3d12_xs.dll!LockhartFootprints). That is exactly what a PC copy from memory into a
// texture expects, so the D3D12 layer can upload the memory as-is. The D3D12 layer also sizes
// the game's texture allocations (#25) to fit this layout.
// Other methods are probes: if the game calls one, the next message box says which.

namespace {
struct Computer {
    D3D12_RESOURCE_DESC desc;
    volatile LONG refs;
};
typedef BOOL(WINAPI* FootprintsFn)(const D3D12_RESOURCE_DESC*, UINT, UINT, D3D12_PLACED_SUBRESOURCE_FOOTPRINT*, UINT*,
                                   UINT64*, UINT64*);
FootprintsFn footprints() {
    static auto f = (FootprintsFn)GetProcAddress(GetModuleHandleW(L"d3d12_xs.dll"), "LockhartFootprints");
    return f;
}
Computer* comp(void* self) { return (Computer*)lh::probe_data(self); }

ULONG WINAPI Comp_AddRef(void* self) { return (ULONG)InterlockedIncrement(&comp(self)->refs); }
ULONG WINAPI Comp_Release(void* self) {
    LONG r = InterlockedDecrement(&comp(self)->refs);
    if (r == 0) VirtualFree(self, 0, MEM_RELEASE);  // probe objects come from VirtualAlloc
    return (ULONG)r;
}
long WINAPI Comp_CopyIntoSubresource(void* self, void* dst, UINT plane, UINT sub, const void* src, UINT srcRowPitch,
                                     UINT srcDepthPitch) {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};
    UINT rows = 0;
    UINT64 rowSize = 0;
    if (!dst || !src || !footprints() || !footprints()(&comp(self)->desc, sub, 1, &fp, &rows, &rowSize, nullptr)) {
        lh::log("XG CopyIntoSubresource(sub %u): no layout for this texture - skipped", sub);
        return 0x80004005;  // E_FAIL
    }
    static volatile LONG n = 0;
    if (InterlockedIncrement(&n) <= 10)
        lh::log("XG CopyIntoSubresource(sub %u, plane %u): %ux%ux%u, format %d, %u rows of %llu bytes at +0x%llx (pitch %u; src pitch %u/%u)",
                sub, plane, fp.Footprint.Width, fp.Footprint.Height, fp.Footprint.Depth, (int)fp.Footprint.Format, rows,
                rowSize, fp.Offset, fp.Footprint.RowPitch, srcRowPitch, srcDepthPitch);
    size_t copy = (size_t)rowSize;
    if (srcRowPitch && srcRowPitch < copy) copy = srcRowPitch;
    uint8_t* d = (uint8_t*)dst + fp.Offset;
    const uint8_t* s = (const uint8_t*)src;
    for (UINT z = 0; z < fp.Footprint.Depth; z++)
        for (UINT y = 0; y < rows; y++)
            memcpy(d + ((size_t)z * rows + y) * fp.Footprint.RowPitch, s + (size_t)z * srcDepthPitch + (size_t)y * srcRowPitch,
                   copy);
    return 0;  // S_OK
}
void** computer_vt() {
    static void** vt = [] {
        void** v = lh::probe_vtable_copy();
        v[0] = (void*)&Comp_AddRef;
        v[1] = (void*)&Comp_Release;
        v[8] = (void*)&Comp_CopyIntoSubresource;
        return v;
    }();
    return vt;
}
}  // namespace

LH_EXPORT(lh_XGCreateTextureComputer, "XGCreateTextureComputer")
extern "C" long lh_XGCreateTextureComputer(const D3D12_RESOURCE_DESC* desc, void** out) {
    if (!desc || !out) return 0x80004003;  // E_POINTER
    void* obj = lh::make_probe_object("XGTextureAddressComputer", computer_vt(), sizeof(Computer));
    if (!obj) return 0x8007000E;
    comp(obj)->desc = *desc;
    comp(obj)->refs = 1;
    *out = obj;
    return 0;
}
