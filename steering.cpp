// SEGA Rally Revo (European PC edition), player one's left stick only.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cmath>

static SHORT steering(SHORT raw) {
    const float t = std::fabs(float(raw)) / (raw < 0 ? 32768.f : 32767.f);
    const float blend = t * t * (3.f - 2.f * t);
    return static_cast<SHORT>(std::lround(raw * (.5f + .5f * blend)));
}

static void adjust(DWORD index, XINPUT_STATE& state) {
    if (index == 0) state.Gamepad.sThumbLX = steering(state.Gamepad.sThumbLX);
}

#ifdef STEERING_TEST
#include <cassert>
#include <cstring>
int main() {
    int last = -32768;
    for (int i = -32768; i <= 32767; ++i) {
        XINPUT_STATE original = {123, {0x1234, 185, 221, SHORT(i), -901, 420, -20}};
        XINPUT_STATE state = original;
        adjust(1, state);
        assert(!std::memcmp(&original, &state, sizeof state));
        adjust(0, state);
        int value = state.Gamepad.sThumbLX;
        assert(value >= last && std::abs(value) <= std::abs(i));
        assert(i <= 0 || std::abs(value + steering(-i)) <= 1);
        last = value;
        state.Gamepad.sThumbLX = SHORT(i);
        assert(!std::memcmp(&original, &state, sizeof state));
    }
    assert(steering(-32768) == -32768 && steering(32767) == 32767 && steering(0) == 0);
    for (int i = 0; i <= 4; ++i) {
        int x = i == 4 ? 32767 : 8192*i;
        printf("%d -> %d\n", x, steering(x));
    }
}
#else
extern "C" DWORD WINAPI RevoGetState(DWORD index, XINPUT_STATE* state) {
    // Forward all device I/O to the system XInput implementation.
    static HMODULE api = LoadLibraryW(L"xinput1_4.dll");
    static auto read = api ? reinterpret_cast<decltype(&XInputGetState)>(
        GetProcAddress(api, "XInputGetState")) : nullptr;
    if (!read) return ERROR_DEVICE_NOT_CONNECTED;
    DWORD result = read(index, state);
    if (result == ERROR_SUCCESS && state && index == 0) {
        const SHORT x = state->Gamepad.sThumbLX;
        adjust(index, *state);
        static bool test = GetFileAttributesA("steering.debug") != INVALID_FILE_ATTRIBUTES;
        if (test && GetFileAttributesA("steering.debug") == INVALID_FILE_ATTRIBUTES) test = false;
        if (test) {
            static thread_local int previous = 99999;
            if (x != previous) {
                previous = x;
                if (FILE* log = fopen("../logs/steering-test.log", "a")) {
                    fprintf(log, "%d %d\n", int(x), int(state->Gamepad.sThumbLX));
                    fclose(log);
                }
            }
        }
    }
    return result;
}
#endif
