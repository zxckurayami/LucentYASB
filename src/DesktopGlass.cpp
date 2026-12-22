// DesktopGlass for YASB 2.0.9. The run-once widget starts this per-session helper.
// All callbacks are out of process and delivered on the message loop thread.
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <chrono>
#include <cmath>
#include "Backdrop.h"

namespace {
constexpr wchar_t hostClass[] = L"Yasb.LiquidGlass.RU.Desktop.1";
constexpr UINT rescan = WM_APP + 1;
enum Timer : UINT_PTR { Startup = 1, Focus, Recheck, SleepBar, ResumeBar, Geometry, Slide, ShellCheck, ToolPrefix };
HWND host, watched, tray;
HWINEVENTHOOK foregroundHook, resizeHook, barHook, showHook, trayMotion, trayState, discoverTray;
HANDLE process, frameTimer;
DWORD pid;
std::wstring executable;
bool sleeping, stopping, waitingForSleep, resuming;
bool wantBars = true, initialDesktop = true;
bool english = false, layoutReady = false;
// Explorer, the taskbar mod and the wallpaper can finish in either order at
// sign-in. This bounded sequence is independent of the foreground event timer.
constexpr UINT shellDelays[]{250, 750, 1500, 3000, 6000, 12000};
unsigned shellCheck;
unsigned attempts;
bool blurAvailable = true;
constexpr size_t barCount = 4;
struct Bar {
    HWND hwnd;
    std::unique_ptr<glass::Surface> backdrop;
    int top;
    int x = -1, width = 0;
};
std::vector<Bar> bars;
std::map<HWND, std::unique_ptr<glass::Surface>> menus;
// The progress value is shared across the four windows and their glass layers.
// 0 = at rest, 1 = entirely above the top of the primary screen.
double progress = 0, destination = 0, from = 0, duration = 0;
bool sliding = false;
double lastTravel = 0;
using Clock = std::chrono::steady_clock;
Clock::time_point started;

DWORD owner(HWND w) {
    DWORD id = 0;
    GetWindowThreadProcessId(w, &id);
    return id;
}
bool isClass(HWND w, const wchar_t* expected) {
    wchar_t cls[128]{};
    return GetClassNameW(w, cls, 128) && !lstrcmpiW(cls, expected);
}
bool isBar(HWND w) {
    wchar_t name[64]{};
    return GetWindowTextW(w, name, 64) && !lstrcmpW(name, L"YasbBar");
}
bool desktop(HWND w) {
    return w && (w == GetShellWindow() || isClass(w, L"Progman") || isClass(w, L"WorkerW") ||
                 isClass(w, L"RainmeterMeterWindow"));
}
HWND foregroundOrDesktop() {
    HWND w = GetForegroundWindow();
    DWORD cloaked = 0;
    // There may be no active window yet, or a hidden shell/input surface may
    // still own focus. Neither should hide the bars or cover them in syncBar.
    if (!w || IsIconic(w) || !IsWindowVisible(w) ||
        (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_NOACTIVATE) ||
        (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked))
        return GetShellWindow();
    return w;
}
bool fullScreen(HWND w) {
    if (!w || desktop(w) || owner(w) == pid || IsIconic(w) || !IsWindowVisible(w) ||
        isClass(w, L"Shell_TrayWnd") || isClass(w, L"Shell_SecondaryTrayWnd") ||
        isClass(w, L"MultitaskingViewFrame") ||
        (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_NOACTIVATE) ||
        MonitorFromWindow(w, MONITOR_DEFAULTTONULL) != MonitorFromPoint({0,0}, MONITOR_DEFAULTTOPRIMARY))
        return false;
    // An ordinary maximized window can fill the monitor when Windhawk retracts
    // the taskbar. Follow the taskbar in that case without unloading the widgets.
    if (IsZoomed(w) && (GetWindowLongPtrW(w, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
        return false;
    MONITORINFO m{sizeof(m)};
    RECT r{};
    if (!GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONULL), &m)) return false;
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)))
        && !GetWindowRect(w, &r)) return false;
    const auto& screen = m.rcMonitor;
    return r.left <= screen.left && r.top <= screen.top &&
           r.right >= screen.right && r.bottom >= screen.bottom;
}
void unhook(HWINEVENTHOOK& h) {
    if (h) UnhookWinEvent(h);
    h = nullptr;
}
void later(Timer t, UINT ms) { SetTimer(host, t, ms, nullptr); }
void settleShell() {
    shellCheck = 0;
    later(ShellCheck, shellDelays[shellCheck]);
}
void stopFrames() {
    if (!sliding) return;
    if (frameTimer) CancelWaitableTimer(frameTimer);
    else KillTimer(host, Slide);
    sliding = false;
}
void startFrames() {
    // A normal WM_TIMER can skip a refresh during an Explorer transition.
    // Request 8 ms ticks only while travelling, with no global clock change.
    if (!frameTimer) frameTimer = CreateWaitableTimerExW(nullptr, nullptr,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE);
    LARGE_INTEGER due{};
    due.QuadPart = -80000;
    sliding = true;
    if (frameTimer && SetWaitableTimer(frameTimer, &due, 8, nullptr, nullptr, FALSE)) return;
    if (frameTimer) { CloseHandle(frameTimer); frameTimer = nullptr; }
    later(Slide, 10);
}
int barY(const Bar& b, const RECT& rect) {
    return b.top - int(std::lround(progress * (b.top + rect.bottom - rect.top)));
}
// Start from YASB's four native anchors, then accommodate media, changing
// percentages and audio labels without letting neighboring capsules overlap.
void arrange(bool initial) {
    if (bars.size() != barCount || (!initial && !layoutReady)) return;
    if (initial) {
        RECT anchors[barCount]{};
        for (size_t i = 0; i < barCount; ++i) {
            auto& r = anchors[i];
            if (!GetWindowRect(bars[i].hwnd, &r) || r.right <= r.left || r.bottom <= r.top) return;
        }
        for (size_t i = 0; i < barCount; ++i) bars[i].x = anchors[i].right;
        std::sort(bars.begin(), bars.end(), [](const Bar& a, const Bar& b){ return a.x < b.x; });
        layoutReady = true;
    }
    int screen = GetSystemMetrics(SM_CXSCREEN);
    int dpi = int(GetDpiForWindow(bars[0].hwnd));
    auto dip = [dpi](int v){ return MulDiv(v, dpi, 96); };
    int edge = dip(14), top = dip(8), room = screen - 2 * edge;
    int height = 0;
    for (auto& b : bars) {
        RECT r{};
        GetWindowRect(b.hwnd, &r);
        b.width = r.right - r.left;
        height = std::max(height, int(r.bottom - r.top));
        b.top = top;
        room -= b.width;
    }
    auto& left = bars[0]; auto& clock = bars[1];
    auto& stats = bars[2]; auto& sound = bars[3];
    left.x = edge;
    sound.x = screen - edge - sound.width;
    if (room >= 3 * dip(10)) {
        int gap = std::clamp(room / 4, dip(10), dip(68));
        stats.x = sound.x - gap - stats.width;
        clock.x = stats.x - gap - clock.width;
    } else {
        clock.top = stats.top = top + height + dip(6);
        clock.x = std::max(edge, (screen - clock.width - stats.width - dip(16)) / 2);
        stats.x = clock.x + clock.width + dip(16);
    }
}
void syncBar(Bar& b, bool raise = false) {
    if (owner(b.hwnd) != pid) return;
    RECT r{};
    if (!GetWindowRect(b.hwnd, &r)) return;
    // Keep both z-order operations synchronous. Otherwise the separate glass
    // surface can be inserted into the temporary topmost band above the labels.
    constexpr UINT flags = SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE;
    bool visible = IsWindowVisible(b.hwnd) != FALSE;
    // Auto-width recalculations by Qt can reset Y in the middle of a slide.
    int y = barY(b, r);
    int x = b.x == -1 ? r.left : b.x;
    if (wantBars && (r.top != y || r.left != x)) {
        SetWindowPos(b.hwnd, nullptr, x, y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
        OffsetRect(&r, x - r.left, y - r.top);
    }
    // Keep the animation in front of a maximizing window. A normal app that
    // actually intersects a capsule keeps its title bar and buttons clickable.
    HWND fg = foregroundOrDesktop();
    RECT app{}, overlap{}, resting{r.left, b.top, r.right, b.top + r.bottom - r.top};
    bool behind = fg && !desktop(fg) && owner(fg) != pid && !IsZoomed(fg) &&
                  !fullScreen(fg) && !(GetWindowLongPtrW(fg, GWL_EXSTYLE) & WS_EX_TOPMOST) &&
                  SUCCEEDED(DwmGetWindowAttribute(fg, DWMWA_EXTENDED_FRAME_BOUNDS, &app, sizeof(app))) &&
                  IntersectRect(&overlap, &app, &resting);
    bool topmost = (GetWindowLongPtrW(b.hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    bool reorder = raise || !visible || (topmost == behind);
    if (wantBars && (reorder || IsIconic(b.hwnd))) {
        if (IsIconic(b.hwnd)) ShowWindowAsync(b.hwnd, SW_SHOWNOACTIVATE);
        SetWindowPos(b.hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags | SWP_SHOWWINDOW);
        if (behind) {
            SetWindowPos(b.hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
            SetWindowPos(b.hwnd, fg, 0, 0, 0, 0, flags);
        }
    } else if (!wantBars && visible) {
        SetWindowPos(b.hwnd, nullptr, 0, 0, 0, 0, flags | SWP_NOZORDER | SWP_HIDEWINDOW);
    }
    if (wantBars && blurAvailable) {
        try {
            if (!b.backdrop) b.backdrop = std::make_unique<glass::Surface>();
            b.backdrop->place(b.hwnd, r, reorder);
        } catch (const winrt::hresult_error&) {
            b.backdrop.reset();
            blurAvailable = false; // Preserve the translucent QSS if system blur is unavailable.
        }
    } else if (b.backdrop) b.backdrop->hide();
}
void moveLayers() {
    if (bars.empty()) return;
    // DeferWindowPos updates the glass and Qt content in one compositor pass.
    HDWP batch = BeginDeferWindowPos(int(bars.size()) * 2);
    constexpr UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOOWNERZORDER;
    for (auto& b : bars) {
        RECT r{};
        if (owner(b.hwnd) != pid || !GetWindowRect(b.hwnd, &r)) continue;
        int y = barY(b, r);
        if (r.top == y) continue;
        if (batch) batch = DeferWindowPos(batch, b.hwnd, nullptr, r.left, y, 0, 0, flags);
        if (batch && b.backdrop && b.backdrop->hwnd) {
            auto& surface = *b.backdrop;
            batch = DeferWindowPos(batch, surface.hwnd, nullptr, r.left, y, 0, 0, flags);
            OffsetRect(&surface.last, 0, y - surface.last.top);
        }
    }
    if (!batch || !EndDeferWindowPos(batch))
        for (auto& b : bars) syncBar(b);
}
void redrawMotion() {
    if (!sliding) return;
    auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    double t = std::clamp(elapsed / duration, 0.0, 1.0);
    // A slight ease at each endpoint keeps the midsection close to the
    // taskbar's measured speed without copying its 4 and 8 pixel steps.
    double u = 0.55*t + 0.45*t*t*(3.0 - 2.0*t);
    progress = from + (destination - from) * u;
    if (t >= 1.0) {
        progress = destination;
        stopFrames();
    }
    moveLayers();
    if (progress >= 1.0 && !sliding) {
        wantBars = false;
        for (auto& b : bars) syncBar(b);
    }
}
void transition(double travel, bool instant) {
    // Infer direction from the shell. Never restart a running animation on
    // intermediate steps. A reversal picks up at the current rendered position.
    double next = destination;
    if (travel >= 1 || travel <= 0) next = travel;
    else if (instant) next = travel >= 0.5 ? 1 : 0;
    else if (travel != lastTravel) next = travel > lastTravel ? 1 : 0;
    lastTravel = travel;
    if (!instant && destination == next) return;
    if (sliding) redrawMotion();
    stopFrames();
    destination = next;
    // Pinned graphs outlive the bar's slide. Their own hide/destroy events
    // release the glass when the user closes them.
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    if (instant || !animate || bars.empty()) {
        progress = next;
        wantBars = next < 1;
        for (auto& b : bars) syncBar(b, wantBars);
        return;
    }
    if (progress == next) return;
    if (!wantBars) {
        wantBars = true;
        for (auto& b : bars) syncBar(b, true);
    }
    from = progress;
    const double distance = std::abs(next - from);
    duration = std::max(32.0, distance * (next > from ? 380.0 : 210.0));
    started = Clock::now();
    startFrames();
}
// Quick Launch exposes both providers through one shared service. The two
// dedicated buttons have distinct window sizes (config.yaml). Send only
// provider text to the verified, focused YASB window, never global input.
HWND toolWindow, loupeWindow;
ULONGLONG loupeClosed;
int toolRetries;
int toolKind(HWND w) {
    RECT r{};
    if (!w || !pid || owner(w) != pid || !IsWindowVisible(w) || !GetWindowRect(w, &r)) return 0;
    int dpi = GetDpiForWindow(w);
    if (!dpi || std::abs(MulDiv(r.bottom - r.top,96,dpi) - 424) > 1) return 0;
    int width = MulDiv(r.right - r.left,96,dpi);
    if (std::abs(width - 674) <= 1) return 1;
    if (std::abs(width - 644) <= 1) return 2;
    return 0;
}
void activateTool() {
    HWND w = toolWindow;
    int kind = toolKind(w);
    if (!kind) return;
    GUITHREADINFO info{sizeof(info)};
    if (GetForegroundWindow() != w || !GetGUIThreadInfo(GetWindowThreadProcessId(w,nullptr), &info)
        || info.hwndFocus != w) {
        if (++toolRetries < 6) later(ToolPrefix, 24);
        return;
    }
    const wchar_t* prefix = english ? (kind == 1 ? L"Clipboard " : L"Color ")
                                    : (kind == 1 ? L"Буфер " : L"Цвет ");
    for (auto p = prefix; *p; ++p) PostMessageW(w, WM_CHAR, *p, 1);
    toolWindow = nullptr;
}
void placeMenu(HWND w, bool show) {
    auto it = menus.find(w);
    if (!IsWindowVisible(w)) { if (it != menus.end()) menus.erase(it); return; }
    if ((!wantBars && it == menus.end()) || owner(w) != pid || GetAncestor(w, GA_ROOT) != w) return;
    wchar_t cls[100]{};
    GetClassNameW(w, cls, ARRAYSIZE(cls));
    bool tip = wcsstr(cls, L"QWindowToolTip") != nullptr;
    bool tool = !tip && wcsstr(cls, L"QWindowTool") && !isBar(w);
    if (!tip && !tool && !wcsstr(cls, L"QWindowPopup")) return;
    RECT rect{};
    if (!GetWindowRect(w, &rect) || rect.right <= rect.left || rect.bottom <= rect.top) return;
    // The eyedropper loupe follows the mouse and must not acquire a rectangular
    // blur behind it. Its return to Quick Launch already contains a HEX value.
    if (tool) {
        int dpi = GetDpiForWindow(w);
        if (!dpi) return;
        int width = MulDiv(rect.right - rect.left, 96, dpi);
        int height = MulDiv(rect.bottom - rect.top, 96, dpi);
        if (std::abs(width - 146) <= 1 && std::abs(height - 182) <= 1) loupeWindow = w;
        if (width < 220 || height < 60) return;
    }
    if (rect.right - rect.left >= GetSystemMetrics(SM_CXSCREEN)) return;
    if (show && !tool && !tip && toolKind(w) && !loupeWindow &&
        (!loupeClosed || GetTickCount64() - loupeClosed > 500)) {
        toolWindow = w;
        toolRetries = 0;
        later(ToolPrefix, 18);
    }
    if (!blurAvailable) return;
    try {
        auto& surface = menus[w];
        if (!surface) surface = std::make_unique<glass::Surface>();
        surface->place(w, rect, show, tip ? 12.f : 24.f);
    } catch (const winrt::hresult_error&) {
        menus.erase(w);
    }
}
void CALLBACK change(HWINEVENTHOOK hook, DWORD event, HWND w, LONG object,
                     LONG child, DWORD, DWORD) {
    if (event == EVENT_SYSTEM_FOREGROUND) {
        later(Focus, 18);
        later(Recheck, 280);  // Explorer can finish its Win+D animation after the event.
    } else if (object == OBJID_WINDOW && child == CHILDID_SELF && w) {
        if (hook == discoverTray) {
            if (isClass(w, L"Shell_TrayWnd")) PostMessageW(host, WM_APP + 2, 0, 0);
        } else if (hook == trayMotion || hook == trayState) {
            if (w == tray) {
                if (event == EVENT_OBJECT_DESTROY) settleShell();
                PostMessageW(host, WM_APP + 2, 0, 0);
            }
        } else if (hook == resizeHook) {
            if (w == watched) later(Geometry, 90);
        } else if (event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_DESTROY) {
            if (w == loupeWindow) {
                loupeWindow = nullptr;
                loupeClosed = GetTickCount64();
            }
            if (w == toolWindow) toolWindow = nullptr;
            menus.erase(w);
        } else if (isBar(w)) {
            for (auto& b : bars) {
                if (b.hwnd == w) {
                    RECT r{};
                    if (bars.size() == barCount && GetWindowRect(w, &r) && r.right - r.left != b.width) {
                        arrange(false);
                        for (auto& item : bars) syncBar(item);
                    } else syncBar(b);
                    return;
                }
            }
            later(Startup, 24);
        } else placeMenu(w, event == EVENT_OBJECT_SHOW);
    }
}
HWINEVENTHOOK listen(DWORD event, DWORD id = 0, DWORD thread = 0) {
    return SetWinEventHook(event, event, nullptr, change, id, thread,
                           WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}
double taskbarTravel(HWND fg) {
    if (!tray || !trayMotion || !trayState || !IsWindow(tray) || !isClass(tray, L"Shell_TrayWnd")) {
        unhook(trayMotion);
        unhook(trayState);
        tray = FindWindowW(L"Shell_TrayWnd", nullptr);
        DWORD explorer = 0;
        DWORD tid = tray ? GetWindowThreadProcessId(tray, &explorer) : 0;
        if (tid && explorer) {
            unhook(discoverTray);
            trayMotion = listen(EVENT_OBJECT_LOCATIONCHANGE, explorer, tid);
            trayState = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE, nullptr,
                change, explorer, tid, WINEVENT_OUTOFCONTEXT);
        } else if (!discoverTray) {
            // Only while Explorer has no taskbar, including a late shell restart.
            discoverTray = listen(EVENT_OBJECT_SHOW);
        }
    }
    // The auto-hide preference stays on even while Windhawk pins the taskbar.
    // Use the visible part of Explorer's real window, ignoring the 2 px reveal strip.
    RECT rect{}, clipped{};
    MONITORINFO info{sizeof(info)};
    if (!tray || !GetWindowRect(tray, &rect) ||
        !GetMonitorInfoW(MonitorFromPoint({0,0}, MONITOR_DEFAULTTOPRIMARY), &info))
        return IsZoomed(fg) ? 1.0 : 0.0;
    if (!IsWindowVisible(tray) || !IntersectRect(&clipped, &rect, &info.rcMonitor)) return 1.0;
    auto height = rect.bottom - rect.top, width = rect.right - rect.left;
    LONG size = width > height ? height : width;
    LONG shown = width > height ? clipped.bottom - clipped.top : clipped.right - clipped.left;
    return std::clamp(double(size - shown) / std::max(1L, size - 2), 0.0, 1.0);
}
void checkFocus(bool finalCheck = false, bool initial = false) {
    if (stopping) return;
    HWND w = foregroundOrDesktop();
    bool full = fullScreen(w);
    double travel = taskbarTravel(w);
    // On the first desktop the auto-hide strip can be all Explorer exposes
    // before Windhawk pins the tray. Do not wait for a first app activation.
    const bool bareDesktop = !w || desktop(w) || w == tray || owner(w) == pid;
    if (!bareDesktop) initialDesktop = false;
    if (initialDesktop && bareDesktop) travel = 0.0;
    transition(full ? 1.0 : travel, initial);
    if (wantBars && !sliding && (w != watched || finalCheck))
        for (auto& b : bars) syncBar(b, (!w || desktop(w)) && finalCheck);
    if (w != watched) {
        watched = w;
        unhook(resizeHook);
        KillTimer(host, SleepBar);
        waitingForSleep = false;
    }
    // Keep the active thread's geometry hook while asleep: F11 does not
    // necessarily generate a new foreground event in either direction.
    if (w && !desktop(w) && w != tray && owner(w) != pid && !resizeHook) {
        DWORD app = 0;
        DWORD thread = GetWindowThreadProcessId(w, &app);
        if (app && thread) resizeHook = listen(EVENT_OBJECT_LOCATIONCHANGE, app, thread);
    }
    if (sleeping) {
        if (!full && travel < 0.5) later(ResumeBar, 100);
        else KillTimer(host, ResumeBar);
        return;
    }
    if (!pid) return;
    if (!full) {
        KillTimer(host, SleepBar);
        waitingForSleep = false;
    } else if (!waitingForSleep) {
        waitingForSleep = true;
        later(SleepBar, 3000);
    }
}
bool attach(HWND w) {
    DWORD id = owner(w);
    HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!p) return false;
    wchar_t path[32768];
    DWORD size = ARRAYSIZE(path);
    if (!QueryFullProcessImageNameW(p, 0, path, &size) ||
        size < 9 || lstrcmpiW(path + size - 9, L"\\yasb.exe")) {
        CloseHandle(p);
        return false;
    }
    executable = path;
    pid = id;
    process = p;
    sleeping = stopping = false;
    barHook = listen(EVENT_OBJECT_LOCATIONCHANGE, pid);
    showHook = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_HIDE, nullptr,
                              change, pid, 0, WINEVENT_OUTOFCONTEXT);
    return true;
}
BOOL CALLBACK collect(HWND w, LPARAM) {
    if ((!pid || owner(w) == pid) && isBar(w) && (pid || attach(w))) {
        // Theme top padding in Qt device-independent pixels.
        bars.push_back({w, nullptr, MulDiv(8, int(GetDpiForWindow(w)), 96)});
    }
    return TRUE;
}
void scan() {
    // The launch widget may notify us immediately after an automatic restart.
    // Retain any in-flight animation when all handles are already known.
    if (pid && layoutReady && bars.size() == barCount && std::all_of(bars.begin(), bars.end(),
        [](const Bar& b){ return owner(b.hwnd) == pid && isBar(b.hwnd); })) {
        checkFocus(true);
        return;
    }
    bars.clear();
    layoutReady = false;
    EnumWindows(collect, 0);
    arrange(true);
    const bool reveal = resuming && layoutReady;
    if (reveal) {
        resuming = false;
        progress = destination = 1;
        wantBars = false;
    }
    checkFocus(false, !reveal);
    // Qt may create the windows at different times as services start.
    // A window reported as visible can still be behind Explorer on Win+D.
    for (auto& b : bars) syncBar(b, wantBars);
    if (pid) later(Recheck, 350);
    if (!layoutReady && ++attempts < 100) later(Startup, 120);
    else if (!pid) PostQuitMessage(0);
}
void suspendYasb() {
    if (!pid || stopping || !fullScreen(foregroundOrDesktop())) {
        checkFocus();
        return;
    }
    // Same local stop command as yasbc. Verify the server belongs to our YASB.
    HANDLE pipe = CreateFileW(L"\\\\.\\pipe\\yasb_pipe_cli", GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) { later(SleepBar, 5000); return; }
    DWORD server = 0, sent = 0, got = 0;
    char reply[4]{};
    if (GetNamedPipeServerProcessId(pipe, &server) && server == pid &&
        WriteFile(pipe, "stop", 4, &sent, nullptr) && sent == 4) {
        // Bound the wait even if the bar stopped processing messages.
        for (int i = 0; i < 75; ++i) {
            DWORD available = 0;
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) break;
            if (available >= 3) {
                stopping = ReadFile(pipe, reply, 3, &got, nullptr) && got == 3 &&
                           !memcmp(reply, "ACK", 3);
                break;
            }
            Sleep(10);
        }
    }
    CloseHandle(pipe);
    if (!stopping) later(SleepBar, 5000);
}
void resumeYasb() {
    HWND w = foregroundOrDesktop();
    if (!sleeping || fullScreen(w) || taskbarTravel(w) >= 0.5) return;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    auto folder = executable.substr(0, executable.find_last_of(L'\\'));
    if (!CreateProcessW(executable.c_str(), nullptr, nullptr, nullptr, FALSE, 0,
                        nullptr, folder.c_str(), &si, &pi)) {
        PostQuitMessage(1);
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    sleeping = false;
    resuming = true;
    attempts = 0;
    later(Startup, 180);
}
LRESULT CALLBACK handle(HWND w, UINT msg, WPARAM key, LPARAM arg) {
    if (msg == rescan) { english = key == 1; attempts = 0; later(Startup, 20); return 0; }
    if (msg == WM_APP + 2) { checkFocus(); return 0; }
    if (msg == WM_DISPLAYCHANGE || msg == WM_SETTINGCHANGE) {
        arrange(false);
        later(Recheck, 120);
    }
    if (msg == WM_CLOSE) { PostQuitMessage(0); return 0; }
    if (msg == WM_TIMER) {
        if (key != Slide) KillTimer(w, key);
        switch (key) {
        case Startup: scan(); break;
        case ToolPrefix: activateTool(); break;
        case ShellCheck:
            checkFocus(true);
            if (++shellCheck < ARRAYSIZE(shellDelays)) later(ShellCheck, shellDelays[shellCheck]);
            break;
        case Slide: redrawMotion(); break;
        case Focus: case Geometry: case Recheck: checkFocus(key != Focus); break;
        case SleepBar: suspendYasb(); break;
        case ResumeBar: resumeYasb(); break;
        }
        return 0;
    }
    return DefWindowProcW(w, msg, key, arg);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND previous = FindWindowExW(HWND_MESSAGE, nullptr, hostClass, nullptr);
    bool quit = !lstrcmpiW(args, L"--exit");
    english = !lstrcmpiW(args, L"--launch en") || !lstrcmpiW(args, L"--en");
    if (previous) PostMessageW(previous, quit ? WM_CLOSE : rescan, english ? 1 : 0, 0);
    if (previous || quit) return 0;
    if (!lstrcmpiW(args, L"--launch") || !lstrcmpiW(args, L"--launch en")) {
        // Do not inherit the CustomWidget stdout pipe. Holding it open would
        // keep YASB waiting for EOF during a fullscreen shutdown.
        wchar_t self[32768]{};
        if (!GetModuleFileNameW(nullptr, self, ARRAYSIZE(self))) return 1;
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        std::wstring command = std::wstring(L"\"") + self + (english ? L"\" --en" : L"\"");
        if (!CreateProcessW(self, command.data(), nullptr, nullptr, FALSE, 0,
                            nullptr, nullptr, &si, &pi)) return 1;
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 0;
    }
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = handle;
    wc.lpszClassName = hostClass;
    if (!RegisterClassW(&wc)) return 1;
    host = CreateWindowExW(0, hostClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, nullptr);
    if (!host || !(foregroundHook = listen(EVENT_SYSTEM_FOREGROUND))) return 1;
    scan();
    settleShell();
    for (;;) {
        HANDLE handles[2]{};
        DWORD count = 0;
        if (process) handles[count++] = process;
        DWORD frameIndex = count;
        if (sliding && frameTimer) handles[count++] = frameTimer;
        DWORD result = MsgWaitForMultipleObjectsEx(count, handles, INFINITE,
                                                   QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED) return 1;
        if (frameIndex < count && result == WAIT_OBJECT_0 + frameIndex) redrawMotion();
        if (process && result == WAIT_OBJECT_0) {
            CloseHandle(process);
            process = nullptr;
            if (!stopping) break;  // Respect a normal quit, including a manual yasbc stop.
            unhook(barHook);
            unhook(showHook);
            unhook(resizeHook);
            KillTimer(host, Startup);
            KillTimer(host, SleepBar);
            stopFrames();
            waitingForSleep = false;
            bars.clear();
            menus.clear();
            toolWindow = loupeWindow = nullptr;
            watched = nullptr;
            pid = 0;
            stopping = false;
            sleeping = true;
            checkFocus();
        }
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return static_cast<int>(msg.wParam);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}
