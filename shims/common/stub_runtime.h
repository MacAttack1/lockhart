// stub_runtime.h - shared helpers for Lockhart shim DLLs.
#pragma once
#include <cstdint>
#include "../../common/lhlog.h"

namespace lh {
// Called by every not-yet-implemented stub. Logs the function, then either stops
// the game with a message (default) or returns 0 if LH_CONTINUE=1 is set.
uint64_t unimplemented(const char* dll, const char* func);
}  // namespace lh

// One generated stub. Index keeps internal names unique and C-safe (some exports are C++ mangled).
#define LH_STUB(idx, dll, func) \
    extern "C" uint64_t lh_stub_##idx(void) { return lh::unimplemented(dll, func); }

// Marks a hand-written implementation for tools/gen_import_map.py:
//   LH_EXPORT(lh_XMemAlloc, "XMemAlloc")
//   extern "C" void* lh_XMemAlloc(size_t size, uint64_t attributes) { ... }
// Expands to nothing; the generator reads it and maps the export in exports.def.
#define LH_EXPORT(ident, exported_name)
