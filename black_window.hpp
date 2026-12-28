// A black window over the game, for the moment your body is changed. ViceHook's drawings last one frame and leave gaps when a
// frame is missed; this stays up until told otherwise, and goes by itself when nobody has asked for it for a while.
#pragma once
#include <windows.h>
#include <atomic>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
namespace black_window {
constexpr ULONGLONG kStale = 2000; // ms without a word from the game's tick
enum State { None, Starting, Up, Broken };
inline std::atomic<int> alpha{0};
inline std::atomic<ULONGLONG> told{0};
inline std::atomic<bool> quit{false};
inline std::atomic<int> state{None};
inline std::atomic<HWND> window{nullptr};
inline std::atomic<bool> anywhere{false}; // for the test, which must not take the keyboard from anyone

struct Find { HWND best = nullptr; LONG area = 0; };
inline BOOL CALLBACK biggest(HWND h, LPARAM p)
{
    auto& f = *reinterpret_cast<Find*>(p);
    DWORD pid = 0;
    RECT r{};
    GetWindowThreadProcessId(h, &pid);
    // the game's own window, not one of the overlays over it
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || IsIconic(h) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW)) ||
        !GetClientRect(h, &r)) return TRUE;
    if (const LONG a = r.right * r.bottom; a > f.area) f = {h, a};
    return TRUE;
}
inline bool in_front()
{
    if (anywhere) return true;
    DWORD pid = 0;
    if (const HWND h = GetForegroundWindow()) GetWindowThreadProcessId(h, &pid);
    return pid == GetCurrentProcessId();
}
inline DWORD WINAPI run(LPVOID module)
{
    wchar_t name[48];
    wsprintfW(name, L"OverkillBlack%p", module);
    WNDCLASSW c{};
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = HMODULE(module);
    c.hbrBackground = HBRUSH(GetStockObject(BLACK_BRUSH));
    c.lpszClassName = name;
    RegisterClassW(&c);
    const HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, name, L"", WS_POPUP, 0, 0, 1, 1,
                                   nullptr, nullptr, c.hInstance, nullptr);
    window = w;
    state = w ? Up : Broken;
    int shown = 0;
    HWND game = nullptr;
    ULONGLONG raise = 0;
    while (w && !quit) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const ULONGLONG now = GetTickCount64();
        int a = now - told < kStale ? alpha.load() : 0;
        if (a > 0 && !in_front()) a = 0; // you are in another program
        if (a > 0 && now >= raise) {     // over the game, and over what was put over it since
            raise = now + 200;
            Find f;
            EnumWindows(biggest, LPARAM(&f));
            game = f.best;
            RECT r{};
            POINT p{};
            if (game && GetClientRect(game, &r) && ClientToScreen(game, &p)) {
                if (!shown) SetLayeredWindowAttributes(w, 0, BYTE(a), LWA_ALPHA);
                SetWindowPos(w, HWND_TOPMOST, p.x, p.y, r.right, r.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            }
        }
        if (!game) a = 0;
        if (a != shown) {
            if (a) SetLayeredWindowAttributes(w, 0, BYTE(a), LWA_ALPHA);
            else { ShowWindow(w, SW_HIDE); raise = 0; }
            shown = a;
        }
        Sleep(a ? 8 : 25);
    }
    window = nullptr;
    if (w) DestroyWindow(w);
    UnregisterClassW(name, c.hInstance);
    if (state == Up) state = None;
    FreeLibraryAndExitThread(HMODULE(module), 0); // (holds the plugin in memory until it is out)
}
// Every tick; 0 to 1. false: no window to be had.
inline bool set(float a)
{
    const int want = a <= 0 ? 0 : a >= 1 ? 255 : int(a * 255);
    alpha = want;
    told = GetTickCount64();
    if (state == Broken) return false;
    if (!want || state != None) return true;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&run), &self)) { state = Broken; return false; }
    quit = false;
    state = Starting;
    if (const HANDLE t = CreateThread(nullptr, 0, run, self, 0, nullptr)) { CloseHandle(t); return true; }
    FreeLibrary(self);
    state = Broken;
    return false;
}
inline void stop() { alpha = 0; quit = true; }
} // namespace black_window
