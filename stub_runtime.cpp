#include "stub_runtime.h"

namespace lh {

static bool continue_mode() {
    static int v = -1;
    if (v < 0) {
        char buf[8] = {};
        v = (GetEnvironmentVariableA("LH_CONTINUE", buf, sizeof(buf)) && buf[0] == '1') ? 1 : 0;
    }
    return v == 1;
}

uint64_t unimplemented(const char* dll, const char* func) {
    log("UNIMPLEMENTED %s!%s", dll, func);
    if (continue_mode()) return 0;
    char msg[512];
    _snprintf_s(msg, sizeof(msg), _TRUNCATE,
                "The game called an Xbox function Lockhart doesn't support yet:\n\n%s  ->  %s\n\n"
                "This is the next thing to implement. Details are in lockhart.log.",
                dll, func);
    MessageBoxA(nullptr, msg, "Lockhart", MB_OK | MB_ICONINFORMATION);
    TerminateProcess(GetCurrentProcess(), 0xC0DE);
    return 0;
}

}  // namespace lh
