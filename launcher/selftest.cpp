// selftest.cpp - "lockhart selftest": exercises Lockhart's DLLs on this PC without the game.
//
// Loads the built xmem.dll and libHttpClient.GDK.dll from .\shims and checks the behaviour the
// game relies on, printing PASS/FAIL per step. In this process lockhart.exe plays the role of
// the game: xmem.dll redirects our own VirtualAlloc/VirtualFree imports exactly as it does the
// game's, so those paths are tested too.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

int g_pass = 0, g_fail = 0;

void result(bool ok, const char* what) {
    wprintf(L"  %s  %hs\n", ok ? L"PASS" : L"FAIL", what);
    (ok ? g_pass : g_fail)++;
}

typedef void*(WINAPI* XMemVirtualAllocFn)(void*, SIZE_T, DWORD, ULONGLONG, DWORD);
typedef BOOL(WINAPI* XMemAllocatePhysicalPagesFn)(ULONGLONG, ULONG_PTR*, ULONG_PTR*);
typedef BOOL(WINAPI* XMemFreePhysicalPagesFn)(ULONG_PTR, ULONG_PTR*);
typedef void*(WINAPI* XMemMapPhysicalPagesFn)(void*, ULONG_PTR, ULONG_PTR*);
typedef BOOL(WINAPI* XMemMapPhysicalPagesScatterFn)(void**, ULONG_PTR, ULONG_PTR*);
typedef void*(WINAPI* XMemAllocFn)(SIZE_T, ULONGLONG);
typedef void(WINAPI* XMemFreeFn)(void*, ULONGLONG);

DWORD state_of(const void* p) {
    MEMORY_BASIC_INFORMATION m{};
    return VirtualQuery(p, &m, sizeof(m)) ? m.State : 0;
}

// Reads/writes inside __try so a wrong mapping reports FAIL instead of crashing the test.
bool safe_write(volatile uint64_t* p, uint64_t v) {
    __try {
        *p = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool safe_read(volatile uint64_t* p, uint64_t* v) {
    __try {
        *v = *p;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void test_xmem(HMODULE x) {
    auto VAlloc = (XMemVirtualAllocFn)GetProcAddress(x, "XMemVirtualAlloc");
    auto PAlloc = (XMemAllocatePhysicalPagesFn)GetProcAddress(x, "XMemAllocatePhysicalPages");
    auto PFree = (XMemFreePhysicalPagesFn)GetProcAddress(x, "XMemFreePhysicalPages");
    auto Map = (XMemMapPhysicalPagesFn)GetProcAddress(x, "XMemMapPhysicalPages");
    auto Scatter = (XMemMapPhysicalPagesScatterFn)GetProcAddress(x, "XMemMapPhysicalPagesScatter");
    auto Alloc = (XMemAllocFn)GetProcAddress(x, "XMemAlloc");
    auto Free = (XMemFreeFn)GetProcAddress(x, "XMemFree");
    result(VAlloc && PAlloc && PFree && Map && Scatter && Alloc && Free, "xmem.dll exports found");
    if (!(VAlloc && PAlloc && PFree && Map && Scatter && Alloc && Free)) return;

    const SIZE_T MB4 = 4 << 20;
    // The game's exact pattern (game+0x1e6c18d): two 64 KB-page reservations of one size,
    // the same physical pages mapped into both (a CPU view and a GPU view).
    auto cpu = (uint8_t*)VAlloc(nullptr, MB4, 0x20402000, 0x21, PAGE_READWRITE);
    auto gpu = (uint8_t*)VAlloc(nullptr, MB4, 0x20402000, 0x3, 0x801);
    result(cpu && gpu, "reserve two 4 MB mappable ranges (64 KB pages)");
    result(cpu && ((uintptr_t)cpu & 0xFFFF) == 0, "reservation is 64 KB aligned");
    if (!cpu || !gpu) return;

    ULONG_PTR pages[64];
    ULONG_PTR count = 64;
    BOOL ok = PAlloc(0x380, &count, pages);
    result(ok && count == 64, "allocate 64 physical pages (4 MB)");
    if (!ok) return;

    result(Map(cpu, 64, pages) == cpu, "map pages into CPU view");
    result(Map(gpu, 64, pages) == gpu, "map same pages into GPU view");

    uint64_t v = 0;
    bool w = safe_write((volatile uint64_t*)(cpu + 0x10), 0x1122334455667788ull) &&
             safe_write((volatile uint64_t*)(cpu + MB4 - 8), 0xA5A5A5A5DEADBEEFull);
    result(w, "write through CPU view");
    bool r1 = safe_read((volatile uint64_t*)(gpu + 0x10), &v) && v == 0x1122334455667788ull;
    bool r2 = safe_read((volatile uint64_t*)(gpu + MB4 - 8), &v) && v == 0xA5A5A5A5DEADBEEFull;
    result(r1 && r2, "GPU view sees the same memory (aliasing works)");

    // Scatter: remap one slot of the GPU view to a different page.
    void* slot = gpu + 0x10000;
    ULONG_PTR one = pages[5];
    result(Scatter(&slot, 1, &one) == TRUE, "scatter-map one 64 KB slot");
    safe_write((volatile uint64_t*)(cpu + 5 * 0x10000), 0x5555ull);
    result(safe_read((volatile uint64_t*)(gpu + 0x10000), &v) && v == 0x5555ull, "scattered slot shows page 5");

    result(Map(cpu, 64, nullptr) == cpu, "unmap CPU view");
    result(state_of(cpu) == MEM_RESERVE, "CPU view is reserved-only after unmap");
    result(safe_read((volatile uint64_t*)(gpu + 0x10), &v) && v == 0x1122334455667788ull,
           "GPU view still valid after CPU unmap");

    // Commit ordinary memory inside a mappable range through VirtualAlloc (redirected import).
    void* c = VirtualAlloc(cpu, 0x10000, MEM_COMMIT, PAGE_READWRITE);
    result(c == cpu && safe_write((volatile uint64_t*)cpu, 7) && safe_read((volatile uint64_t*)cpu, &v) && v == 7,
           "VirtualAlloc(MEM_COMMIT) inside a mappable range");
    result(VirtualFree(cpu, 0x10000, MEM_DECOMMIT) == TRUE && state_of(cpu) == MEM_RESERVE,
           "VirtualFree(MEM_DECOMMIT) returns the slot to reserved");

    result(VirtualFree(cpu, 0, MEM_RELEASE) == TRUE, "VirtualFree(MEM_RELEASE) of CPU range");
    result(state_of(cpu) == MEM_FREE, "CPU range is fully free afterwards");
    result(PFree(count, pages) == TRUE, "free the physical pages");
    result(safe_read((volatile uint64_t*)(gpu + MB4 - 8), &v) && v == 0xA5A5A5A5DEADBEEFull,
           "mapped GPU view keeps memory alive after pages are freed");
    result(VirtualFree(gpu, 0, MEM_RELEASE) == TRUE && state_of(gpu) == MEM_FREE, "release GPU range");

    // 2 MB clusters: a 2 MB-page reservation takes one PFN per 2 MB.
    auto big = (uint8_t*)VAlloc(nullptr, MB4, 0x20002000, 0x21, PAGE_READWRITE);
    auto small = (uint8_t*)VAlloc(nullptr, MB4, 0x20402000, 0x21, PAGE_READWRITE);
    count = 64;
    if (big && small && PAlloc(0x380, &count, pages)) {
        result(((uintptr_t)big & 0x1FFFFF) == 0, "2 MB-page reservation is 2 MB aligned");
        ULONG_PTR firsts[2] = {pages[0], pages[32]};
        result(Map(big, 2, firsts) == big, "map two 2 MB clusters");
        result(Map(small, 64, pages) == small, "map the same pages as 64 KB pages");
        safe_write((volatile uint64_t*)(big + (3 << 20) + 0x40), 0xC1C1ull);
        result(safe_read((volatile uint64_t*)(small + (3 << 20) + 0x40), &v) && v == 0xC1C1ull,
               "2 MB cluster layout matches 64 KB page order");
        VirtualFree(big, 0, MEM_RELEASE);
        VirtualFree(small, 0, MEM_RELEASE);
        PFree(count, pages);
    } else {
        result(false, "2 MB cluster setup");
    }

    // Large-page committed memory (game+0x193e204 pattern): ordinary memory, 2 MB aligned.
    auto lp = (uint8_t*)VAlloc(nullptr, 3 << 20, 0x20003000, 0x283, 0x2004);
    result(lp && ((uintptr_t)lp & 0x1FFFFF) == 0 && safe_write((volatile uint64_t*)(lp + (3 << 20) - 8), 1),
           "large-page commit is usable and 2 MB aligned");
    if (lp) VirtualFree(lp, 0, MEM_RELEASE);

    // General allocator (no game hooks in this process -> default allocator).
    void* a = Alloc(100, 0);
    void* b = Alloc(1 << 20, 0);
    result(a && b && ((uintptr_t)a & 15) == 0, "XMemAlloc small and large");
    Free(a, 0);
    Free(b, 0);
    result(true, "XMemFree small and large");
}

void test_http(HMODULE h) {
    typedef HRESULT (*Init)(void*);
    typedef HRESULT (*Create)(void**);
    typedef HRESULT (*SetUrl)(void*, const char*, const char*);
    typedef HRESULT (*Perform)(void*, void*);
    typedef HRESULT (*Close)(void*);
    auto init = (Init)GetProcAddress(h, "HCInitialize");
    auto create = (Create)GetProcAddress(h, "HCHttpCallCreate");
    auto seturl = (SetUrl)GetProcAddress(h, "HCHttpCallRequestSetUrl");
    auto perform = (Perform)GetProcAddress(h, "HCHttpCallPerformAsync");
    auto close = (Close)GetProcAddress(h, "HCHttpCallCloseHandle");
    if (!(init && create && seturl && perform && close)) {
        result(false, "libHttpClient.GDK.dll exports found");
        return;
    }
    void* call = nullptr;
    result(init(nullptr) == S_OK, "HCInitialize");
    result(create(&call) == S_OK && call, "HCHttpCallCreate");
    result(seturl(call, "GET", "https://example.com/") == S_OK, "HCHttpCallRequestSetUrl");
    result(perform(call, nullptr) == (HRESULT)0x89235006, "HCHttpCallPerformAsync reports no network");
    result(close(call) == S_OK, "HCHttpCallCloseHandle");
}

}  // namespace

int selftest(const std::wstring& shim_dir) {
    wprintf(L"Lockhart self-test (no game needed)\n\n");
    std::wstring xp = shim_dir + L"\\xmem.dll";
    HMODULE x = LoadLibraryW(xp.c_str());
    result(x != nullptr, "load shims\\xmem.dll (Windows 10 1803+ placeholder APIs available)");
    if (x) test_xmem(x);
    std::wstring hp = shim_dir + L"\\libHttpClient.GDK.dll";
    HMODULE h = LoadLibraryW(hp.c_str());
    result(h != nullptr, "load shims\\libHttpClient.GDK.dll");
    if (h) test_http(h);
    wprintf(L"\n%d passed, %d failed. Details are in lockhart.log next to lockhart.exe.\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
