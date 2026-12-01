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
#include <d3d12.h>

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

// ------------------------------------------------------------------ device (Stage 2 begins)
// The Xbox ID3D12Device keeps the PC method order (checked at game+0x2478731: slot 26
// GetCustomHeapProperties(node 1, heap types 1/2/3); game+0x247878a: slot 8
// CreateCommandQueue(desc, riid, &queue)), so each slot is implemented on top of a real PC
// device as the game reaches it. Methods returning a structure are called Xbox-style as
// fn(&result, device, args...) and are written that way here.
namespace {

struct DeviceData {
    ID3D12Device* real;
};
struct QueueData {
    ID3D12CommandQueue* real;
    D3D12_COMMAND_QUEUE_DESC desc;
};
struct FenceData {
    ID3D12Fence* real;
};

template <class T> T* data(void* self) { return (T*)lh::probe_data(self); }

void** g_queueVt;
void** g_fenceVt;

// Every wrapped Xbox object keeps its real PC object as the first field of its data.
IUnknown* real_of(void* wrapped) { return wrapped ? *(IUnknown**)lh::probe_data(wrapped) : nullptr; }
ID3D12Fence* fence_of(void* wrapped) { return wrapped ? data<FenceData>(wrapped)->real : nullptr; }

// ---- ID3D12Object slot 6 SetName, shared by all wrappers
HRESULT WINAPI Object_SetName(void* self, const wchar_t* name) {
    auto o = (ID3D12Object*)real_of(self);
    return o ? o->SetName(name) : S_OK;
}

// ---- fence: PC slots 8 GetCompletedValue, 9 SetEventOnCompletion, 10 Signal
UINT64 WINAPI Fence_GetCompletedValue(void* self) { return fence_of(self)->GetCompletedValue(); }
HRESULT WINAPI Fence_SetEventOnCompletion(void* self, UINT64 value, HANDLE event) {
    return fence_of(self)->SetEventOnCompletion(value, event);
}
HRESULT WINAPI Fence_Signal(void* self, UINT64 value) { return fence_of(self)->Signal(value); }

// ---- command queue: PC slots 14 Signal, 15 Wait, 16 GetTimestampFrequency
HRESULT WINAPI Queue_Signal(void* self, void* fence, UINT64 value) {
    return data<QueueData>(self)->real->Signal(fence_of(fence), value);
}
HRESULT WINAPI Queue_Wait(void* self, void* fence, UINT64 value) {
    return data<QueueData>(self)->real->Wait(fence_of(fence), value);
}
HRESULT WINAPI Queue_GetTimestampFrequency(void* self, UINT64* freq) {
    return data<QueueData>(self)->real->GetTimestampFrequency(freq);
}

HRESULT WINAPI Device_CreateFence(void* self, UINT64 initial, D3D12_FENCE_FLAGS flags, REFIID, void** out) {
    if (!out) return E_POINTER;
    *out = nullptr;
    ID3D12Device* real = data<DeviceData>(self)->real;
    static volatile LONG logged = 0;
    if (InterlockedIncrement(&logged) <= 8) lh::log("device #36 CreateFence(initial %llu, flags 0x%x)", initial, (unsigned)flags);
    if (!real) return E_FAIL;
    // Keep only flags a PC fence accepts on a single GPU (SHARED is fine; cross-adapter is not).
    D3D12_FENCE_FLAGS pc = (D3D12_FENCE_FLAGS)(flags & D3D12_FENCE_FLAG_SHARED);
    ID3D12Fence* f = nullptr;
    HRESULT hr = real->CreateFence(initial, pc, __uuidof(ID3D12Fence), (void**)&f);
    if (FAILED(hr)) {
        lh::log("  PC CreateFence failed 0x%08lX", (unsigned long)hr);
        return hr;
    }
    void* obj = lh::make_probe_object("ID3D12Fence (Xbox)", g_fenceVt, sizeof(FenceData));
    if (!obj) {
        f->Release();
        return E_OUTOFMEMORY;
    }
    data<FenceData>(obj)->real = f;
    *out = obj;
    return S_OK;
}

D3D12_HEAP_PROPERTIES* WINAPI Device_GetCustomHeapProperties(D3D12_HEAP_PROPERTIES* ret, void* self, UINT nodeMask,
                                                             D3D12_HEAP_TYPE type) {
    ID3D12Device* real = data<DeviceData>(self)->real;
    if (real) {
        *ret = real->GetCustomHeapProperties(0, type);
    } else {
        *ret = D3D12_HEAP_PROPERTIES{D3D12_HEAP_TYPE_CUSTOM, D3D12_CPU_PAGE_PROPERTY_WRITE_BACK, D3D12_MEMORY_POOL_L0, 1, 1};
    }
    static volatile LONG logged = 0;
    if (InterlockedIncrement(&logged) <= 4)
        lh::log("device #26 GetCustomHeapProperties(node %u, type %d) -> cpu page %d, pool %d", nodeMask, (int)type,
                (int)ret->CPUPageProperty, (int)ret->MemoryPoolPreference);
    return ret;
}

HRESULT WINAPI Device_CreateCommandQueue(void* self, const D3D12_COMMAND_QUEUE_DESC* desc, REFIID, void** out) {
    if (!out || !desc) return E_POINTER;
    *out = nullptr;
    ID3D12Device* real = data<DeviceData>(self)->real;
    lh::log("device #8 CreateCommandQueue(type %d, priority %d, flags 0x%x, node mask 0x%x)", (int)desc->Type,
            desc->Priority, (unsigned)desc->Flags, desc->NodeMask);
    if (!real) return E_FAIL;
    D3D12_COMMAND_QUEUE_DESC pc = *desc;
    pc.Flags = (D3D12_COMMAND_QUEUE_FLAGS)(pc.Flags & D3D12_COMMAND_QUEUE_FLAG_DISABLE_GPU_TIMEOUT);
    pc.NodeMask = 0;
    if (pc.Priority != D3D12_COMMAND_QUEUE_PRIORITY_NORMAL && pc.Priority != D3D12_COMMAND_QUEUE_PRIORITY_HIGH)
        pc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;  // global realtime needs admin rights on PC
    ID3D12CommandQueue* q = nullptr;
    HRESULT hr = real->CreateCommandQueue(&pc, __uuidof(ID3D12CommandQueue), (void**)&q);
    if (FAILED(hr)) {
        lh::log("  PC CreateCommandQueue failed 0x%08lX", (unsigned long)hr);
        return hr;
    }
    void* obj = lh::make_probe_object("ID3D12CommandQueue (Xbox)", g_queueVt, sizeof(QueueData));
    if (!obj) {
        q->Release();
        return E_OUTOFMEMORY;
    }
    data<QueueData>(obj)->real = q;
    data<QueueData>(obj)->desc = pc;
    *out = obj;
    return S_OK;
}

ID3D12Device* create_pc_device() {
    typedef HRESULT(WINAPI * CreateFn)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    auto create = pc_d3d12() ? (CreateFn)GetProcAddress(pc_d3d12(), "D3D12CreateDevice") : nullptr;
    if (!create) return nullptr;
    ID3D12Device* dev = nullptr;
    HRESULT hr = create(nullptr, D3D_FEATURE_LEVEL_12_0, __uuidof(ID3D12Device), (void**)&dev);
    if (FAILED(hr)) {
        lh::log("d3d12: PC D3D12CreateDevice failed 0x%08lX", (unsigned long)hr);
        return nullptr;
    }
    LUID luid = dev->GetAdapterLuid();
    lh::log("d3d12: real PC device created (adapter LUID %08lx:%08lx)", (unsigned long)luid.HighPart,
            (unsigned long)luid.LowPart);
    return dev;
}

}  // namespace

LH_EXPORT(lh_D3D12XboxCreateDevice, "D3D12XboxCreateDevice")
extern "C" HRESULT WINAPI lh_D3D12XboxCreateDevice(void* adapter, const void* params, const void* riid, void** device) {
    lh::log("D3D12XboxCreateDevice(adapter %p)", adapter);
    log_dwords("params", params, 16);
    log_guid("riid", riid);
    if (!device) return S_FALSE;  // "could a device be created?" -> yes
    static void* instance = [] {
        g_queueVt = lh::probe_vtable_copy();
        g_queueVt[6] = (void*)&Object_SetName;
        g_queueVt[14] = (void*)&Queue_Signal;
        g_queueVt[15] = (void*)&Queue_Wait;
        g_queueVt[16] = (void*)&Queue_GetTimestampFrequency;
        g_fenceVt = lh::probe_vtable_copy();
        g_fenceVt[6] = (void*)&Object_SetName;
        g_fenceVt[8] = (void*)&Fence_GetCompletedValue;
        g_fenceVt[9] = (void*)&Fence_SetEventOnCompletion;
        g_fenceVt[10] = (void*)&Fence_Signal;
        void** vt = lh::probe_vtable_copy();
        vt[6] = (void*)&Object_SetName;
        vt[8] = (void*)&Device_CreateCommandQueue;
        vt[26] = (void*)&Device_GetCustomHeapProperties;
        vt[36] = (void*)&Device_CreateFence;
        void* obj = lh::make_probe_object("ID3D12Device (Xbox)", vt, sizeof(DeviceData));
        if (obj) data<DeviceData>(obj)->real = create_pc_device();
        return obj;
    }();
    *device = instance;
    return instance ? S_OK : E_OUTOFMEMORY;
}
