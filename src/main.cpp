// CronusEmu - Xbox 360 system plugin (load through Dashlaunch).
// Runs Cronus Zen .gpc scripts from Hdd:\Cronus\1.gpc .. 10.gpc on the controller input
// of whatever game is running. L3 + R3 + RB cycles: off -> 1 -> 2 ... -> 10 -> off.
// Going back to the dashboard unloads the active script.
#include <xtl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ppcintrinsics.h>
#include "gpc.h"
#include "pad.h"
#include "detour.h"

// ---------------------------------------------------------------------------
// Kernel / xam imports. Declared the same way as in Claude Pck, so they resolve
// from the XDK's default libraries with no extra .lib.
// ---------------------------------------------------------------------------
typedef struct _STRING { USHORT Length; USHORT MaximumLength; PCHAR Buffer; } STRING, *PSTRING;
extern "C" {
    NTSYSAPI DWORD NTAPI XamGetCurrentTitleId(VOID);
    NTSYSAPI DWORD NTAPI ExCreateThread(IN PHANDLE pHandle, IN DWORD dwStackSize, IN LPDWORD lpThreadId, IN PVOID apiThreadStartup,
                                        IN LPTHREAD_START_ROUTINE lpStartAddress, IN LPVOID lpParameter, IN DWORD dwCreationFlagsMod);
    NTSYSAPI LONG NTAPI ObCreateSymbolicLink(IN PSTRING SymbolicLinkName, IN PSTRING DeviceName);
    VOID XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), PVOID StartContext, DWORD dwExitCode);
}

// Looks up a system export by ordinal (xam.xex / xboxkrnl.exe).
static void* ResolveFunction(const char* moduleName, DWORD ordinal) {
    HMODULE module = GetModuleHandle(moduleName);
    if (module == NULL) return NULL;
    return (void*)GetProcAddress(module, (LPCSTR)ordinal);
}

typedef int (*XNotifyQueueUI_t)(DWORD type, DWORD userIndex, DWORD areas, const WCHAR* text, void* context);
static XNotifyQueueUI_t g_XNotifyQueueUI = NULL;

// Titles that count as "the dashboard": scripts unload and the hotkey is ignored there.
static const DWORD kDashboardTitles[] = {
    0xFFFE07D1,  // official Xbox 360 dashboard
    0xFFFF011D,  // Aurora
    0xF5D20000   // Freestyle Dash
};
#define XAM_INPUT_GET_STATE  401          // xam.xex export ordinal of XamInputGetState
#define SLOT_COUNT           10
#define HOTKEY_BUTTONS       (XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB | XINPUT_GAMEPAD_RIGHT_SHOULDER)  // L3 + R3 + RB
#define SCRIPT_DIR           "Hdd:\\Cronus"

// ---------------------------------------------------------------------------
// State shared between the input hook (game threads) and the worker thread
// ---------------------------------------------------------------------------
static CRITICAL_SECTION g_cs;
static gpc::Script*     g_script = NULL;     // active script, NULL = off
static int              g_slot = 0;          // 0 = off, 1..10
static volatile LONG    g_cycleRequests = 0; // hotkey presses waiting for the worker
static volatile LONG    g_activePad = 0;     // pad that pressed the hotkey; scripts run on it
static bool             g_hotkeyDown[4];
static LONGLONG         g_lastTickUs = 0;
static int              g_tickIn[gpc::IO_COUNT], g_tickOut[gpc::IO_COUNT];
static bool             g_haveOut = false;
static XINPUT_GAMEPAD   g_lastPad;
static DWORD            g_packet = 0;
static LARGE_INTEGER    g_perfFreq;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
static void Log(const char* fmt, ...) {
    FILE* f = fopen(SCRIPT_DIR "\\log.txt", "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputs("\r\n", f);
    fclose(f);
}

static void Notify(const char* fmt, ...) {
    static WCHAR wide[128]; // only called from the worker thread
    char text[128];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(text, sizeof(text) - 1, fmt, ap);
    va_end(ap);
    text[sizeof(text) - 1] = 0;
    int i = 0;
    for (; text[i] && i < 127; i++) wide[i] = (WCHAR)(unsigned char)text[i];
    wide[i] = 0;
    if (g_XNotifyQueueUI != NULL)
        g_XNotifyQueueUI(34 /* exclaim */, 0xFF /* any user */, 1 /* system area */, wide, NULL);
}

static LONGLONG NowUs() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return c.QuadPart * 1000000 / g_perfFreq.QuadPart;
}

static bool OnDashboard() {
    DWORD title = XamGetCurrentTitleId();
    for (int i = 0; i < (int)(sizeof(kDashboardTitles) / sizeof(kDashboardTitles[0])); i++)
        if (title == kDashboardTitles[i]) return true;
    return false;
}

static void MountHdd() {
    if (GetFileAttributesA("Hdd:\\") == 0xFFFFFFFF) {
        static char link[] = "\\System??\\Hdd:";
        static char device[] = "\\Device\\Harddisk0\\Partition1";
        STRING l, d;
        l.Buffer = link;   l.Length = (USHORT)strlen(link);   l.MaximumLength = l.Length + 1;
        d.Buffer = device; d.Length = (USHORT)strlen(device); d.MaximumLength = d.Length + 1;
        ObCreateSymbolicLink(&l, &d);
    }
    CreateDirectoryA(SCRIPT_DIR, NULL);
}

// ---------------------------------------------------------------------------
// Script loading (worker thread only)
// ---------------------------------------------------------------------------
static void SavePvars(gpc::Script* s, int slot) {
    if (!s || !s->pvarDirty) return;
    char path[64];
    sprintf(path, SCRIPT_DIR "\\%d.pvar", slot);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fwrite(s->pvar, sizeof(s->pvar), 1, f);
    fwrite(s->pvarSet, sizeof(s->pvarSet), 1, f);
    fclose(f);
}

static void LoadPvars(gpc::Script* s, int slot) {
    char path[64];
    sprintf(path, SCRIPT_DIR "\\%d.pvar", slot);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    if (fread(s->pvar, sizeof(s->pvar), 1, f) != 1 || fread(s->pvarSet, sizeof(s->pvarSet), 1, f) != 1) {
        memset(s->pvar, 0, sizeof(s->pvar));
        memset(s->pvarSet, 0, sizeof(s->pvarSet));
    }
    fclose(f);
}

// Swaps the active script. s may be NULL (off).
static void Activate(gpc::Script* s, int slot) {
    EnterCriticalSection(&g_cs);
    gpc::Script* old = g_script;
    int oldSlot = g_slot;
    g_script = s;
    g_slot = slot;
    g_lastTickUs = 0;
    g_haveOut = false;
    LeaveCriticalSection(&g_cs);
    SavePvars(old, oldSlot);
    delete old;
}

// Returns 0 = no such file, 1 = loaded, -1 = file exists but did not compile.
static int LoadSlot(int slot) {
    char path[64];
    sprintf(path, SCRIPT_DIR "\\%d.gpc", slot);
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 4 * 1024 * 1024) { fclose(f); return 0; }
    char* src = (char*)malloc(size);
    if (!src) { fclose(f); return 0; }
    size = (long)fread(src, 1, size, f);
    fclose(f);

    gpc::Script* s = new gpc::Script();
    bool ok = s->Compile(src, (int)size);
    free(src);
    for (size_t i = 0; i < s->warnings.size(); i++) Log("%d.gpc warning: %s", slot, s->warnings[i].c_str());
    if (!ok) {
        Log("%d.gpc error: %s", slot, s->error.c_str());
        Notify("Cronus: %d.gpc error, %s", slot, s->error.c_str());
        delete s;
        Activate(NULL, slot); // stay on this slot number so the next press moves on
        return -1;
    }
    s->slot = slot;
    LoadPvars(s, slot);
    Activate(s, slot);
    Notify("Cronus: %d.gpc loaded", slot);
    return 1;
}

static void TurnOff(bool notify) {
    bool wasOn = g_slot != 0;
    Activate(NULL, 0);
    if (notify && wasOn) Notify("Cronus: scripts off");
}

// Next existing script after the current slot; past the last one turns scripts off.
static void CycleSlot() {
    for (int n = g_slot + 1; n <= SLOT_COUNT; n++)
        if (LoadSlot(n) != 0) return;
    if (g_slot == 0) Notify("Cronus: no scripts in Hdd:\\Cronus");
    TurnOff(true);
}

// ---------------------------------------------------------------------------
// Input hook
// ---------------------------------------------------------------------------
// Same detour class Claude Pck uses (iMoD1998's), so the hook is written the way
// that already works on this console.
typedef DWORD (*XamInputGetState_t)(DWORD dwUserIndex, DWORD dwFlags, PXINPUT_STATE pState);
static Detour g_inputDetour;

// Caller holds g_cs and g_script is not NULL.
static void RunScript(XINPUT_STATE* st) {
    gpc::Script* s = g_script;
    gpc::Pad pad;
    int in[gpc::IO_COUNT];
    pad.buttons = st->Gamepad.wButtons;
    pad.lt = st->Gamepad.bLeftTrigger;  pad.rt = st->Gamepad.bRightTrigger;
    pad.lx = st->Gamepad.sThumbLX;      pad.ly = st->Gamepad.sThumbLY;
    pad.rx = st->Gamepad.sThumbRX;      pad.ry = st->Gamepad.sThumbRY;
    gpc::PadToIo(pad, in);

    // Run one VM cycle per tickMs of real time that passed since the last poll.
    LONGLONG now = NowUs();
    LONGLONG tickUs = (LONGLONG)s->tickMs * 1000;
    int cycles = 1;
    if (g_lastTickUs != 0) {
        cycles = (int)((now - g_lastTickUs) / tickUs);
        if (cycles > 10) { cycles = 10; g_lastTickUs = now - cycles * tickUs; }
    } else {
        g_lastTickUs = now - tickUs;
    }
    for (int i = 0; i < cycles; i++) {
        memcpy(g_tickIn, in, sizeof(in));
        s->Tick(in, g_tickOut);
        g_haveOut = true;
    }
    g_lastTickUs += cycles * tickUs;
    if (!g_haveOut) return;

    gpc::IoToPad(g_tickIn, g_tickOut, pad);
    st->Gamepad.wButtons = pad.buttons;
    st->Gamepad.bLeftTrigger = pad.lt;  st->Gamepad.bRightTrigger = pad.rt;
    st->Gamepad.sThumbLX = pad.lx;      st->Gamepad.sThumbLY = pad.ly;
    st->Gamepad.sThumbRX = pad.rx;      st->Gamepad.sThumbRY = pad.ry;

    // Games skip states whose packet number did not change, so keep our own counter.
    if (memcmp(&g_lastPad, &st->Gamepad, sizeof(XINPUT_GAMEPAD)) != 0) {
        g_lastPad = st->Gamepad;
        g_packet++;
    }
    st->dwPacketNumber = g_packet;
}

static DWORD XamInputGetStateHook(DWORD dwUserIndex, DWORD dwFlags, PXINPUT_STATE pState) {
    DWORD result = g_inputDetour.GetOriginal<XamInputGetState_t>()(dwUserIndex, dwFlags, pState);
    if (result != ERROR_SUCCESS || pState == NULL || dwUserIndex > 3) return result;

    bool down = (pState->Gamepad.wButtons & HOTKEY_BUTTONS) == HOTKEY_BUTTONS;
    if (down && !g_hotkeyDown[dwUserIndex]) {
        InterlockedExchange(&g_activePad, (LONG)dwUserIndex);
        InterlockedIncrement(&g_cycleRequests);
    }
    g_hotkeyDown[dwUserIndex] = down;

    if (g_script != NULL && (LONG)dwUserIndex == g_activePad) {
        EnterCriticalSection(&g_cs);
        if (g_script != NULL) RunScript(pState);
        LeaveCriticalSection(&g_cs);
    }
    return result;
}

static bool InstallHook() {
    void* addr = ResolveFunction("xam.xex", XAM_INPUT_GET_STATE);
    if (addr == NULL) return false;
    g_inputDetour = Detour(addr, (const void*)XamInputGetStateHook);
    return g_inputDetour.Install();
}

// Same setup Claude Pck does: find XNotifyQueueUI and, on a retail kernel, let it be
// called from a system thread.
static void SetupNotify() {
    g_XNotifyQueueUI = (XNotifyQueueUI_t)ResolveFunction("xam.xex", 656);
    bool devkit = (*(DWORD*)0x8E038610 & 0x8000) ? false : true;
    if (!devkit) *(volatile WORD*)0x816A3158 = 0x4800;
}

// ---------------------------------------------------------------------------
// Worker thread: file loading, notifications, dashboard watch
// ---------------------------------------------------------------------------
static volatile bool g_hookOk = false;

static DWORD WINAPI WorkerThread(LPVOID) {
    MountHdd();
    Sleep(5000); // let the dashboard finish starting before the first notification
    if (!g_hookOk) {
        Log("could not hook XamInputGetState");
        Notify("CronusEmu: input hook failed");
        return 0;
    }
    Log("CronusEmu started, input hook installed");
    Notify("CronusEmu loaded - L3+R3+RB in game");
    for (;;) {
        Sleep(50);
        if (OnDashboard()) {
            InterlockedExchange(&g_cycleRequests, 0);
            if (g_slot != 0 || g_script != NULL) TurnOff(false);
            continue;
        }
        if (InterlockedExchange(&g_cycleRequests, 0) != 0) {
            Log("hotkey pressed in title %08X, slot was %d", XamGetCurrentTitleId(), g_slot);
            CycleSlot();
        }

        gpc::Script* s = g_script;
        if (s != NULL) {
            int wanted = -1;
            const char* fault = NULL;
            EnterCriticalSection(&g_cs);
            if (g_script != NULL) {
                wanted = g_script->requestedSlot;
                g_script->requestedSlot = -1;
                if (g_script->faulted) fault = g_script->error.c_str();
            }
            LeaveCriticalSection(&g_cs);
            if (fault != NULL) {
                Log("%d.gpc stopped: %s", g_slot, fault);
                Notify("Cronus: %d.gpc stopped, %s", g_slot, fault);
                Activate(NULL, g_slot);
            } else if (wanted == 0) {
                TurnOff(true);
            } else if (wanted >= 1 && wanted <= SLOT_COUNT) {
                if (LoadSlot(wanted) == 0) Notify("Cronus: %d.gpc not found", wanted);
            }
        }
    }
}

BOOL APIENTRY DllMain(HANDLE hModule, DWORD dwReason, LPVOID lpReserved) {
    if (dwReason == DLL_PROCESS_ATTACH) {
        InitializeCriticalSection(&g_cs);
        QueryPerformanceFrequency(&g_perfFreq);
        memset(g_hotkeyDown, 0, sizeof(g_hotkeyDown));
        memset(&g_lastPad, 0, sizeof(g_lastPad));
        SetupNotify();
        g_hookOk = InstallHook();

        // ExCreateThread flags are the kernel's, not Win32's: 0x1 = suspended, 0x2 = system thread.
        HANDLE thread = NULL;
        DWORD threadId = 0;
        ExCreateThread(&thread, 0x20000, &threadId, (PVOID)XapiThreadStartup, WorkerThread, NULL, 0x2 | 0x1);
        if (thread != NULL) {
            XSetThreadProcessor(thread, 4);
            ResumeThread(thread);
            CloseHandle(thread);
        }
    }
    return TRUE;
}
