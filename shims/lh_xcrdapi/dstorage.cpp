// lh_xcrdapi - replacement for XCRDAPI.dll (DirectStorage on Xbox Series).
//
// The game (game+0x1d8e4f0) calls DStorageGetFactory(riid, &factory) - the same shape as PC's
// DStorageGetFactory(REFIID, void**) - asking for IID {62959D11-D45F-4884-A0A3-F7862EA243AE}.
// It then immediately calls factory method #8 (vtable +0x40) with 0x2000000 (32 MB) and only
// checks the HRESULT sign; that is almost certainly the staging-buffer size setter, so we
// accept it. The factory pointer is used without a NULL check, so a probe object is returned
// rather than an error. Stage 2: real queues/files mapped onto Win32 overlapped IO.
#include "stub_runtime.h"
#include "probe.h"

namespace {
const lh::ProbeRule kFactoryRules[] = {
    {8, 0 /*S_OK*/, "set staging buffer size"},
};
}  // namespace

LH_EXPORT(lh_DStorageGetFactory, "DStorageGetFactory")
extern "C" HRESULT WINAPI lh_DStorageGetFactory(const void* riid, void** factory) {
    if (!factory) return E_POINTER;
    if (riid) {
        auto g = (const uint8_t*)riid;
        lh::log("DStorageGetFactory({%08lX-%04X-%04X-...})", *(const unsigned long*)g, *(const unsigned short*)(g + 4),
                *(const unsigned short*)(g + 6));
    }
    *factory = lh::make_probe("IDStorageFactory (Xbox)", kFactoryRules, (int)(sizeof(kFactoryRules) / sizeof(kFactoryRules[0])));
    return *factory ? S_OK : E_OUTOFMEMORY;
}
