// SEGA Rally Revo (European PC edition), player one's left stick only.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cmath>

static SHORT steering(SHORT raw) {
    const float t = std::fabs(float(raw)) / (raw < 0 ? 32768.f : 32767.f);
    const float blend = t * t * (3.f - 2.f * t);
    return static_cast<SHORT>(std::lround(raw * (.40f + .60f * blend)));
}

static void adjust(DWORD index, XINPUT_STATE& state) {
    if (index == 0) state.Gamepad.sThumbLX = steering(state.Gamepad.sThumbLX);
}

// The offline player profile stores a presence bit (2) and a selection bit (1).
// Never touch empty slots, championship standings or the developer autosave flags.
static bool enableSelection(volatile DWORD* slots) {
    for (int i=0; i<66; ++i) {
        DWORD value=slots[i];
        if (i>=34 && i<42) {
            if (value) return false;
        } else if (value!=2 && value!=3) return false;
    }
    for (int i=0; i<66; ++i)
        if ((i<34 || i>=42) && slots[i]==2) slots[i]=3;
    return true;
}

#ifndef STEERING_TEST
static bool verifiedGame() {
    // The launcher checks the full digest before setting this process-local flag.
    char flag[2]={};
    if (GetEnvironmentVariableA("REVO_LOCAL_ROSTER",flag,sizeof(flag))!=1 || flag[0]!='1')
        return false;
    auto base=reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!base) return false;
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    return nt->Signature==IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp==1189175239u
        && nt->OptionalHeader.AddressOfEntryPoint==0xab117
        && nt->OptionalHeader.SizeOfImage==0x78d000;
}

static void refreshRoster() {
    static const bool enabled=verifiedGame();
    if (!enabled) return;
    static thread_local ULONGLONG next=0;
    ULONGLONG now=GetTickCount64();
    if (now<next) return;
    next=now+250;
    auto base=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    enableSelection(reinterpret_cast<volatile DWORD*>(base+0x549d30));
}
#endif

#ifdef STEERING_TEST
#include <cassert>
#include <cstring>
int main() {
    DWORD flags[68]={};
    for (int i=0;i<66;i++) if (i<34 || i>=42) flags[i]=2;
    flags[66]=77;
    flags[65]=0;
    assert(!enableSelection(flags) && flags[0]==2);
    flags[65]=2;
    assert(enableSelection(flags) && enableSelection(flags));
    for(int i=0;i<66;i++) assert(flags[i]==(i>=34 && i<42 ? 0u : 3u));
    assert(flags[66]==77);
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
        // No point in the new curve should be more aggressive than v0.1.3.
        float t = std::fabs(float(i)) / (i < 0 ? 32768.f : 32767.f);
        int former = int(std::lround(i * (.5f + .5f * (t*t*(3.f-2.f*t)))));
        assert(std::abs(value) <= std::abs(former));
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
        refreshRoster();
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
