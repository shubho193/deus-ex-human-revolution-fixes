// Separate world / viewmodel FOV for Deus Ex: Human Revolution - Director's Cut (Steam, DXHRDC.exe).
// Loaded as a version.dll proxy; patches the game in memory only.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- version.dll proxy
#define EXPORTS(X) X(GetFileVersionInfoA) X(GetFileVersionInfoByHandle) X(GetFileVersionInfoExA) \
 X(GetFileVersionInfoExW) X(GetFileVersionInfoSizeA) X(GetFileVersionInfoSizeExA) \
 X(GetFileVersionInfoSizeExW) X(GetFileVersionInfoSizeW) X(GetFileVersionInfoW) X(VerFindFileA) \
 X(VerFindFileW) X(VerInstallFileA) X(VerInstallFileW) X(VerLanguageNameA) X(VerLanguageNameW) \
 X(VerQueryValueA) X(VerQueryValueW)
#define X(n) static FARPROC p_##n; extern "C" __declspec(naked) void x_##n() { __asm { jmp dword ptr [p_##n] } }
EXPORTS(X)
#undef X

static bool LoadRealVersionDll() {
    wchar_t path[MAX_PATH + 16];
    UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    wcscat_s(path, L"\\version.dll");
    HMODULE m = LoadLibraryW(path);
    if (!m) return false;
#define X(n) p_##n = GetProcAddress(m, #n);
    EXPORTS(X)
#undef X
    return true;
}

// ---------------------------------------------------------------- state
static const DWORD PREF = 0x400000;            // addresses below are for the preferred image base
static BYTE* g_base;
static BYTE* At(DWORD va) { return g_base + (va - PREF); }

static char g_ini[MAX_PATH], g_log[MAX_PATH];
static volatile float g_world = 0;             // 0 = follow the in-game slider
static volatile float g_vm = 75;
static volatile LONG g_hotkeys = 1;
static volatile LONG g_worldInt = 75, g_vmInt = 75;
static volatile LONG* g_worldPtr = &g_worldInt; // same layout the game expects: pointer -> int
static volatile LONG* g_vmPtr = &g_vmInt;
static volatile LONG g_hits = 0;
static volatile float g_lastScale = 1;

static void Log(const char* fmt, ...) {
    FILE* f; if (fopen_s(&f, g_log, "a")) return;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f); fclose(f);
}
static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static int SliderFov() {
    int* p = *(int**)At(0x1c7a4ac);            // g_fov
    return p ? *p : 75;
}
static float WorldFov() { return g_world > 0 ? g_world : (float)SliderFov(); }

static float ReadFloat(const char* key, float def) {
    char b[32]; GetPrivateProfileStringA("FOV", key, "", b, sizeof b, g_ini);
    char* e; float v = strtof(b, &e);
    return e == b || !(v == v) ? def : v;
}
static void LoadIni() {
    float w = ReadFloat("WorldFOV", 0), v = ReadFloat("ViewmodelFOV", 75);
    g_world = w <= 0 ? 0 : Clamp(w, 50, 130);
    g_vm = Clamp(v, 40, 120);
    g_hotkeys = GetPrivateProfileIntA("FOV", "Hotkeys", 1, g_ini);
}
static void SaveIni() {
    char b[32];
    sprintf_s(b, "%g", g_world); WritePrivateProfileStringA("FOV", "WorldFOV", b, g_ini);
    sprintf_s(b, "%g", g_vm);    WritePrivateProfileStringA("FOV", "ViewmodelFOV", b, g_ini);
}
static void SyncInts() {
    g_worldInt = (LONG)(WorldFov() + 0.5f);
    g_vmInt = (LONG)(g_vm + 0.5f);
}

// ---------------------------------------------------------------- viewmodel projection hook
typedef float* (__cdecl* BuildVmProj_t)(float* out, const float* proj, float zBias, float zScale);
typedef void* (__cdecl* GetScene_t)();
typedef bool (__thiscall* IsCinematic_t)(void*);

// True while the game drives the camera from g_fov. False in iron sights / scopes and cinematics,
// where it uses its fixed design FOV and the viewmodel must stay 1:1 with the world.
static bool UsesPlayerFov() {
    if (!*At(0x1c8fe8c) || *At(0x1c8fe8d)) return false;
    void* s = ((GetScene_t)At(0x4a5330))();
    return s && !((IsCinematic_t)At(0x47c050))(s);
}

static float CurrentScale() {
    static LARGE_INTEGER freq, last; static float cur = 1; static bool init;
    const float r = 3.14159265f / 360.0f;
    float target = UsesPlayerFov() ? tanf(g_worldInt * r) / tanf(g_vm * r) : 1.0f;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    if (!init) { QueryPerformanceFrequency(&freq); init = true; cur = target; }
    else {
        float dt = (float)((now.QuadPart - last.QuadPart) / (double)freq.QuadPart);
        cur = dt > 0.5f ? target : cur + (target - cur) * (1 - expf(-dt / 0.06f)); // ease in/out of aiming
    }
    last = now;
    return cur;
}

static float* __cdecl BuildVmProjHook(float* out, const float* proj, float zBias, float zScale) {
    float* r = ((BuildVmProj_t)At(0x5835c0))(out, proj, zBias, zScale);
    float s = CurrentScale();
    out[0] *= s;   // X
    out[5] *= s;   // Y
    g_lastScale = s; InterlockedIncrement(&g_hits);
    return r;
}

// ---------------------------------------------------------------- patches
struct Patch { DWORD va; int len; BYTE expect[8]; DWORD abs; int kind; const void* target; };
enum { ABS32, CALL, NOPS };
static Patch patches[] = {
    // the camera reads our world FOV instead of g_fov
    { 0x6a2f21, 5, {0xA1},       0x1c7a4ac, ABS32, &g_worldPtr },
    // the game's "slide the arms at high FOV" correction follows the viewmodel FOV
    { 0x718bc6, 5, {0xA1},       0x1c7a4ac, ABS32, &g_vmPtr },
    { 0x782604, 6, {0x8B, 0x0D}, 0x1c7a4ac, ABS32, &g_vmPtr },
    // every place that builds a first-person projection matrix
    { 0x718ce0, 5, {0xE8}, 0x5835c0, CALL, (const void*)&BuildVmProjHook },
    { 0x7825d2, 5, {0xE8}, 0x5835c0, CALL, (const void*)&BuildVmProjHook },
    { 0x6304fb, 5, {0xE8}, 0x5835c0, CALL, (const void*)&BuildVmProjHook },
    { 0x752b2f, 5, {0xE8}, 0x5835c0, CALL, (const void*)&BuildVmProjHook },
    { 0x75be48, 5, {0xE8}, 0x5835c0, CALL, (const void*)&BuildVmProjHook },
    // refresh those matrices every frame, not only when the camera FOV changes
    { 0x718b75, 6, {0x0F, 0x84}, 0x718dfe, NOPS, 0 },
};

static bool Matches(const Patch& p) {
    BYTE* a = At(p.va); int op = p.len - 4;
    if (memcmp(a, p.expect, op)) return false;
    DWORD v = *(DWORD*)(a + op), want = (DWORD)At(p.abs);
    return p.kind == ABS32 ? v == want : (DWORD)a + p.len + v == want;
}
static bool Install() {
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != 0x52840914 || nt->OptionalHeader.SizeOfImage < 0x1be5000) {
        Log("Unsupported executable (timestamp %08lX). Mod disabled.", nt->FileHeader.TimeDateStamp);
        return false;
    }
    for (Patch& p : patches) if (!Matches(p)) { Log("Unexpected code at %06lX. Mod disabled.", p.va); return false; }
    for (Patch& p : patches) {
        BYTE* a = At(p.va); DWORD old;
        if (!VirtualProtect(a, p.len, PAGE_EXECUTE_READWRITE, &old)) { Log("VirtualProtect failed at %06lX", p.va); return false; }
        if (p.kind == NOPS) memset(a, 0x90, p.len);
        else *(DWORD*)(a + p.len - 4) = (DWORD)p.target - (p.kind == CALL ? (DWORD)a + p.len : 0);
        VirtualProtect(a, p.len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), a, p.len);
    }
    return true;
}

// ---------------------------------------------------------------- live reload + hotkeys
static ULONGLONG IniTime() {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExA(g_ini, GetFileExInfoStandard, &d)) return 0;
    return ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static bool Focused() {
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static DWORD WINAPI Worker(void*) {
    ULONGLONG stamp = IniTime(); bool was[4] = {}, dirty = false, logged = false; DWORD tick = 0;
    const int keys[4] = { VK_PRIOR, VK_NEXT, VK_HOME, VK_END };
    for (;; Sleep(30), ++tick) {
        bool active = g_hotkeys && Focused();
        for (int i = 0; i < 4; ++i) {
            bool down = active && (GetAsyncKeyState(keys[i]) & 0x8000);
            if (down && !was[i]) {
                if (i < 2) g_vm = Clamp(g_vm + (i ? -1.f : 1.f), 40, 120);
                else g_world = Clamp(WorldFov() + (i == 3 ? -1.f : 1.f), 50, 130);
                dirty = true;
            }
            was[i] = down;
        }
        if (tick % 16 == 0) {
            if (dirty) { SaveIni(); stamp = IniTime(); dirty = false; }
            else { ULONGLONG t = IniTime(); if (t && t != stamp) { stamp = t; LoadIni(); } }
            if (!logged && g_hits) { logged = true;
                Log("Viewmodel hook active: world %ld, viewmodel %g, scale %.4f", g_worldInt, g_vm, g_lastScale); }
        }
        SyncInts();
    }
}

// ---------------------------------------------------------------- stutter fix
// The game polls with Sleep(1) in its render/loader waits but never raises the timer resolution, so each
// can take up to 15.6 ms. Ask for 0.5 ms, and stop Windows 11 from ignoring that request.
static void TimerFix() {
    if (!GetPrivateProfileIntA("Performance", "TimerFix", 1, g_ini)) { Log("Timer fix off"); return; }
    struct { ULONG Version, ControlMask, StateMask; } st = { 1, 4, 0 }; // IGNORE_TIMER_RESOLUTION = off
    typedef BOOL (WINAPI* SetInfo_t)(HANDLE, int, void*, DWORD);
    SetInfo_t setInfo = (SetInfo_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation");
    BOOL ok = setInfo && setInfo(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &st, sizeof st);
    typedef LONG (NTAPI* SetRes_t)(ULONG, BOOLEAN, ULONG*);
    SetRes_t setRes = (SetRes_t)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtSetTimerResolution");
    ULONG cur = 0; LONG r = setRes ? setRes(5000, TRUE, &cur) : -1;
    Log("Timer fix: status %08lX, resolution %.2f ms, throttling opt-out %s", r, cur / 10000.0, ok ? "ok" : "failed");
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(inst);
    if (!LoadRealVersionDll()) return FALSE;
    char exe[MAX_PATH]; GetModuleFileNameA(0, exe, MAX_PATH);
    char* name = strrchr(exe, '\\'); name = name ? name + 1 : exe;
    if (_stricmp(name, "DXHRDC.exe")) return TRUE;      // plain proxy for anything else
    GetModuleFileNameA(inst, g_ini, MAX_PATH);
    char* s = strrchr(g_ini, '\\'); if (!s) return TRUE;
    s[1] = 0; strcpy_s(g_log, g_ini);
    strcat_s(g_ini, "FOVMod.ini"); strcat_s(g_log, "FOVMod.log");
    DeleteFileA(g_log);
    TimerFix();
    g_base = (BYTE*)GetModuleHandleA(0);
    LoadIni(); 
    if (g_world > 0) g_worldInt = (LONG)(g_world + 0.5f);
    g_vmInt = (LONG)(g_vm + 0.5f);
    if (!Install()) return TRUE;
    Log("Patched OK. WorldFOV=%g (0 = in-game slider), ViewmodelFOV=%g", g_world, g_vm);
    CloseHandle(CreateThread(0, 0, Worker, 0, 0, 0));
    return TRUE;
}
