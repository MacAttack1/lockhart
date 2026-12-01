// lh_gameinput - the game imports GameInput.dll by ordinal 1 (GameInputCreate).
// PC has the same API through the GameInput redistributable, so forward to it.
// Risk to verify: the Xbox title may ask for a newer IGameInput interface version
// than the installed PC runtime provides; if creation fails we log the HRESULT.
#include "stub_runtime.h"

typedef HRESULT(WINAPI* GameInputCreateFn)(void** out);

LH_EXPORT(lh_GameInputCreate, "#1")
extern "C" HRESULT WINAPI lh_GameInputCreate(void** out) {
    static GameInputCreateFn real = nullptr;
    if (!real) {
        wchar_t path[MAX_PATH];
        GetSystemDirectoryW(path, MAX_PATH);
        wcscat_s(path, L"\\GameInput.dll");
        HMODULE m = LoadLibraryW(path);
        if (m) real = (GameInputCreateFn)GetProcAddress(m, "GameInputCreate");
        if (!real) {
            lh::log("GameInput: PC runtime not found (%ls). Install the GameInput redistributable.", path);
            if (out) *out = nullptr;
            return E_NOINTERFACE;
        }
    }
    HRESULT hr = real(out);
    lh::log("GameInputCreate -> 0x%08lX", (unsigned long)hr);
    return hr;
}
