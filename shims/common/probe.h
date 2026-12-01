// probe.h - "probe" COM objects for Xbox interfaces Lockhart doesn't implement yet.
//
// A probe is a stand-in object with a 512-entry vtable. When the game calls a method on it,
// Lockhart logs the interface name, the method's vtable index, the first three arguments and
// the caller, then stops the game (or returns 0 with LH_CONTINUE=1). That tells us exactly
// which methods to implement next, in the order the game needs them.
//
// Built-in behaviour: #0 QueryInterface logs the requested IID and returns E_NOINTERFACE;
// #1 AddRef / #2 Release return 1 silently. Rules can make further methods return a fixed
// value (logged once) so the game can get past methods whose effect doesn't matter yet.
//
// The object reserves 0x200 zeroed bytes after the vtable pointer: Xbox graphics objects
// (IGraphicsUnknown) keep their reference count inline and the game updates it directly.
#pragma once
#include <cstdint>

namespace lh {

struct ProbeRule {
    int index;          // vtable slot
    uint64_t result;    // value returned in RAX
    const char* note;   // what we believe the method is (for the log)
};

void* make_probe(const char* interface_name, const ProbeRule* rules = nullptr, int rule_count = 0);

}  // namespace lh
