// lh_xg_xs - replacement for xg_xs.dll, the Xbox "XG" texture layout library.
//
// XGSuggestSwizzleMode(desc, flags, &layout) -> HRESULT
//   From game+0x144eccaa9: the game builds a D3D12_RESOURCE_DESC and passes &desc.Layout as the
//   output; when it picks a mode itself it stores 0x100 | mode there (0x102, 0x10A seen), and it
//   asks XG only when its own choice is "auto" (0xFF). Lockhart answers 0x100 | 0: swizzle mode 0
//   is AMD's ADDR_SW_LINEAR, so textures the game lays out itself are plain row-major - the easiest
//   layout to hand to a PC GPU. The D3D12 layer turns any 0x1xx layout into the PC default.
#include "stub_runtime.h"

LH_EXPORT(lh_XGSuggestSwizzleMode, "XGSuggestSwizzleMode")
extern "C" long lh_XGSuggestSwizzleMode(const void* desc, uint32_t flags, uint32_t* layout) {
    if (layout) *layout = 0x100;  // linear
    static volatile LONG n = 0;
    if (InterlockedIncrement(&n) <= 5) lh::log("XGSuggestSwizzleMode(flags 0x%x) -> linear (0x100)", flags);
    (void)desc;
    return 0;  // S_OK
}
