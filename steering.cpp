// SEGA Rally Revo (European PC edition), player one's left stick only.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <cstdio>
#include <cmath>

static float gain(float kmh) {
    if (!(kmh > 60.f)) return 1.f;
    if (kmh < 100.f) return 1.f - (kmh-60.f)*(.15f/40.f);
    if (kmh < 150.f) return .85f - (kmh-100.f)*(.20f/50.f);
    if (kmh < 200.f) return .65f - (kmh-150.f)*(.10f/50.f);
    return .55f;
}

static float previousGain(float kmh) {
    if (!(kmh > 100.f)) return gain(kmh);
    if (kmh < 150.f) return .85f - (kmh-100.f)*(.15f/50.f);
    if (kmh < 200.f) return .70f - (kmh-150.f)*(.10f/50.f);
    return .60f;
}

static SHORT steering(SHORT raw, float kmh) {
    const float t = std::fabs(float(raw)) / (raw < 0 ? 32768.f : 32767.f);
    const float blend = t * t * (3.f - 2.f * t);
    const float progressive = raw * (.40f + .60f * blend);
    // Small corrections follow speed. Ease back into the original full range.
    const float travel = raw == -32768 ? 1.f : std::fabs(float(raw))/32767.f;
    const float u = travel > .5f ? (2.f*travel-1.f) : 0.f;
    const float restore = u*u*(3.f-2.f*u);
    // Keep v0.1.5 exactly for tight turns, including the last 15% of travel.
    float sensitivity = gain(kmh);
    if (travel >= .85f) sensitivity = previousGain(kmh);
    else if (travel > .5f) {
        const float q = (travel-.5f)/.35f;
        sensitivity += (previousGain(kmh)-sensitivity)*q*q*(3.f-2.f*q);
    }
    return static_cast<SHORT>(std::lround(progressive * (1.f-(1.f-sensitivity)*(1.f-restore))));
}

static void adjust(DWORD index, XINPUT_STATE& state, float kmh) {
    if (index == 0) state.Gamepad.sThumbLX = steering(state.Gamepad.sThumbLX, kmh);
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
    if (GetEnvironmentVariableA("REVO_MATCHED_BUILD",flag,sizeof(flag))!=1 || flag[0]!='1')
        return false;
    auto base=reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    if (!base) return false;
    auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    auto nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    return nt->Signature==IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp==1189175239u
        && nt->OptionalHeader.AddressOfEntryPoint==0xab117
        && nt->OptionalHeader.SizeOfImage==0x78d000;
}

// The first local driver's speedometer takes the length of the vehicle's
// velocity vector, before conversion to the configured display units.
// A track change can invalidate the car at any time. Never keep its address.
template<class T>
static bool fetch(DWORD addr, T& out) {
    SIZE_T n=0;
    return addr>=0x10000 && addr<0xfff00000 &&
        ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(addr),
                          &out,sizeof(out),&n) && n==sizeof(out);
}

static float vehicleSpeed() {
    const auto base=reinterpret_cast<DWORD>(GetModuleHandleW(nullptr));
    DWORD player,car,vt,physics,body;
    float v[3];
    if (!fetch(base+0x5493f4,player) || !fetch(player+0x848,car) ||
        !fetch(car,vt) || vt<base+0x27b000 || vt>=base+0x301000) return 0;
    DWORD velocityGetter,bodyGetter;
    if (!fetch(vt+0x30,velocityGetter) || velocityGetter!=base+0x49eb0 ||
        !fetch(vt+0x64,bodyGetter) || bodyGetter!=base+0x49dc0 ||
        !fetch(car+4,physics) || !fetch(physics+8,body) || !fetch(body+0x170,v)) return 0;
    float s=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
    return s>=0.f && s<14400.f ? 3.6f*std::sqrt(s) : 0.f;
}

static float speedKmh() {
    static const bool enabled=verifiedGame();
    if (!enabled) return 0.f;
    static thread_local ULONGLONG next=0;
    static thread_local float kmh=0;
    ULONGLONG now=GetTickCount64();
    if (now>=next) {
        kmh=vehicleSpeed();
        next=now+15;
    }
    return kmh;
}

// Car and route cards cache locks before the next controller poll.
// For installed slots use the presence bit at both availability checks.
// Enable factory liveries at profile initialization without adding mileage.
static bool catalogAtLoad() {
    if (!verifiedGame() || GetFileAttributesA("revo-roster.on")==INVALID_FILE_ATTRIBUTES)
        return false;
    auto base=reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    struct Edit { DWORD offset; BYTE before,after; };
    const Edit edits[]={
        {0x18f668,1,2}, // car selection
        {0x211219,1,2}, // include the Lakeside region
        {0x2110c5,1,2}, // available routes
        {0x22b7fa,1,2}, // region has at least one selectable route
        {0x241e34,1,2}, // course card
        {0x18f42b,0x1b,0x33}, // initialize available to one regardless of distance
        // Fall through to the game's regular access grants, preserving real scores.
        {0x220ba4,0x4f,0}, // event groups within a championship
        {0x222c9b,0x4e,0}  // championship classes
    };
    for (const auto& e:edits)
        if (base[e.offset]!=e.before) return false;
    constexpr int total=sizeof(edits)/sizeof(edits[0]);
    DWORD old[total],unused;
    int count=0;
    for (const auto& e:edits) {
        if (!VirtualProtect(base+e.offset,1,PAGE_EXECUTE_READWRITE,&old[count])) break;
        ++count;
    }
    const bool ready=count==total;
    if (ready) for (const auto& e:edits) base[e.offset]=e.after;
    // The car and livery edits share a page. Restore protections in reverse.
    while (count>0) {
        --count;
        BYTE* address=base+edits[count].offset;
        VirtualProtect(address,1,old[count],&unused);
        if (ready) FlushInstructionCache(GetCurrentProcess(),address,1);
    }
    return ready;
}

static void refreshRoster() {
    static const bool enabled=catalogAtLoad();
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
    static constexpr float speeds[]={0,60,80,100,125,150,175,200,240};
    static constexpr float gains[]={1,1,.925f,.85f,.75f,.65f,.60f,.55f,.55f};
    int prev[65536]={};
    for (int k=0;k<9;k++) {
        const float kmh=speeds[k];
        assert(std::fabs(gain(kmh)-gains[k])<.00001f);
        int last=-32768;
        for (int i=-32768;i<=32767;++i) {
            XINPUT_STATE original={123,{0x1234,185,221,SHORT(i),-901,420,-20}};
            XINPUT_STATE state=original;
            adjust(1,state,kmh);
            assert(!std::memcmp(&original,&state,sizeof state));
            adjust(0,state,kmh);
            int value=state.Gamepad.sThumbLX;
            assert(value>=last && std::abs(value)<=std::abs(i));
            assert(i<=0 || std::abs(value+steering(-i,kmh))<=1);
            if (k) assert(std::abs(value)<=prev[i+32768]);
            prev[i+32768]=std::abs(value);
            float t=std::fabs(float(i))/(i<0?32768.f:32767.f);
            float old=i*(.4f+.6f*(t*t*(3.f-2.f*t)));
            if (kmh<=60) assert(value==std::lround(old));
            if (t<=.5f) assert(std::fabs(value-old*gains[k])<.501f);
            float travel=i==-32768?1.f:std::fabs(float(i))/32767.f;
            float u=travel>.5f?(2.f*travel-1.f):0.f;
            int prior=int(std::lround(old*(1.f-(1.f-previousGain(kmh))*(1.f-u*u*(3.f-2.f*u)))));
            assert(std::abs(value)<=std::abs(prior));
            if (kmh<=100 || travel>=.85f) assert(value==prior);
            last=value;
            state.Gamepad.sThumbLX=SHORT(i);
            assert(!std::memcmp(&original,&state,sizeof state));
        }
        assert(steering(-32768,kmh)==-32768 && steering(32767,kmh)==32767 && steering(0,kmh)==0);
        printf("%3.0f km/h: %d %d %d %d\n",kmh,steering(8192,kmh),steering(16384,kmh),
               steering(24576,kmh),steering(32767,kmh));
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
        const float kmh=speedKmh();
        adjust(index, *state, kmh);
        static bool test = GetFileAttributesA("steering.debug") != INVALID_FILE_ATTRIBUTES;
        if (test && GetFileAttributesA("steering.debug") == INVALID_FILE_ATTRIBUTES) test = false;
        if (test) {
            static thread_local ULONGLONG nextLog=0;
            auto now=GetTickCount64();
            if (now>=nextLog) {
                nextLog=now+50;
                if (FILE* log = fopen("../logs/steering-test.log", "a")) {
                    fprintf(log,"%d %d %.2f %.4f %u %u\n",int(x),int(state->Gamepad.sThumbLX),
                            kmh,gain(kmh),unsigned(state->Gamepad.bLeftTrigger),unsigned(state->Gamepad.bRightTrigger));
                    fclose(log);
                }
            }
        }
    }
    return result;
}
#endif
