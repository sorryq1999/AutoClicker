// Автокликер 2.1 (RU/EN) — Win32, без зависимостей.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "resource.h"

#define WM_APP_STOPPED  (WM_APP + 1)
#define WM_APP_CAPTURED (WM_APP + 2)
#define WM_APP_PICKED   (WM_APP + 3)
#define WM_APP_PICKDONE (WM_APP + 4)
#define WM_APP_HKDOWN   (WM_APP + 5)
#define WM_APP_HKUP     (WM_APP + 6)
#define WM_APP_ESC      (WM_APP + 7)
#define TIMER_STATUS 1

#define TYPE_SINGLE 0
#define TYPE_DOUBLE 1
#define TYPE_HOLD   2

static int g_en;                     // 1 — английский интерфейс
static int g_langSetting;            // 0 авто, 1 русский, 2 английский
#define T(ru, en) (g_en ? (en) : (ru))
#define APP_TITLE T(L"Автокликер", L"AutoClicker")

typedef struct {
    double interval, rnd, hold, duration;
    LONG times;
    int fixed, x, y;
    int isKey, button, type;
    UINT vk, mods;
} Cfg;

static HINSTANCE g_inst;
static HWND   g_hwnd;
static HANDLE g_stopEvt, g_thread, g_hookThread, g_mutex;
static DWORD  g_hookTid;
static volatile LONG g_count, g_running;
static double g_startTime;
static Cfg    g_cfg;
static double g_freq;

static volatile UINT g_hkVk = VK_F6, g_hkMods = 0;
static UINT g_actVk = VK_SPACE, g_actMods = 0;
static volatile int g_capture;      // 0 нет, 1 горячая клавиша, 2 клавиша действия
static volatile int g_picking;
static volatile int g_escStop = 1;
static volatile int g_hkDown;
static volatile UINT g_swallowUp;   // vk, отпускание которого надо проглотить
static int  g_activation;           // 0 переключение, 1 пока держу
static WCHAR g_ini[MAX_PATH];
static unsigned long long g_rng;
static BOOL g_elevated;

// ---------------- утилиты ----------------
static double Now(void) {
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    return (double)t.QuadPart / g_freq;
}

static double Rnd01(void) {
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
    return (double)(g_rng >> 11) / 9007199254740992.0;
}

static double GetNum(int id) {
    WCHAR b[64]; GetDlgItemTextW(g_hwnd, id, b, 64);
    for (WCHAR *p = b; *p; ++p) if (*p == L',') *p = L'.';
    return wcstod(b, NULL);
}

static void SetNum(int id, double v) {
    WCHAR b[64]; swprintf(b, 64, L"%g", v);
    SetDlgItemTextW(g_hwnd, id, b);
}

static int IsChecked(int id) { return IsDlgButtonChecked(g_hwnd, id) == BST_CHECKED; }
static int ComboSel(int id) { return (int)SendDlgItemMessageW(g_hwnd, id, CB_GETCURSEL, 0, 0); }

static int IsMouseVk(UINT vk) { return vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2; }

static int IsExtendedVk(UINT vk) {
    switch (vk) {
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_RCONTROL: case VK_RMENU:
    case VK_DIVIDE: case VK_NUMLOCK: case VK_SNAPSHOT: case VK_LWIN: case VK_RWIN: case VK_APPS:
        return 1;
    }
    return 0;
}

static int IsModifierVk(UINT vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN:
        return 1;
    }
    return 0;
}

static UINT CurMods(void) {
    UINT m = 0;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) m |= MOD_CONTROL;
    if (GetAsyncKeyState(VK_MENU) & 0x8000)    m |= MOD_ALT;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000)   m |= MOD_SHIFT;
    if ((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) m |= MOD_WIN;
    return m;
}

static void KeyName(UINT vk, UINT mods, WCHAR *out, int n) {
    out[0] = 0;
    if (mods & MOD_CONTROL) wcscat(out, L"Ctrl+");
    if (mods & MOD_ALT)     wcscat(out, L"Alt+");
    if (mods & MOD_SHIFT)   wcscat(out, L"Shift+");
    if (mods & MOD_WIN)     wcscat(out, L"Win+");
    WCHAR nm[64] = L"";
    if (vk == VK_MBUTTON) wcscpy(nm, T(L"Колёсико мыши", L"Mouse wheel"));
    else if (vk == VK_XBUTTON1) wcscpy(nm, T(L"Мышь 4 (назад)", L"Mouse 4 (back)"));
    else if (vk == VK_XBUTTON2) wcscpy(nm, T(L"Мышь 5 (вперёд)", L"Mouse 5 (forward)"));
    else if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) swprintf(nm, 64, L"%lc", (WCHAR)vk);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) swprintf(nm, 64, L"Num %d", vk - VK_NUMPAD0);
    else {
        UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        LONG lp = (LONG)(sc << 16) | (IsExtendedVk(vk) ? (1 << 24) : 0);
        if (!sc || !GetKeyNameTextW(lp, nm, 64)) swprintf(nm, 64, L"VK 0x%02X", vk);
    }
    wcsncat(out, nm, n - wcslen(out) - 1);
}

// ---------------- ввод ----------------
static void SendKey(UINT vk, int up) {
    INPUT in = {0};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = (WORD)vk;
    in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (IsExtendedVk(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &in, sizeof(INPUT));
}

static void SendMouse(int button, int up) {
    static const DWORD dn[3] = {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
    static const DWORD upf[3] = {MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
    INPUT in = {0};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = up ? upf[button] : dn[button];
    SendInput(1, &in, sizeof(INPUT));
}

static void Mods(UINT mods, int up) {
    if (!up) {
        if (mods & MOD_CONTROL) SendKey(VK_CONTROL, 0);
        if (mods & MOD_ALT)     SendKey(VK_MENU, 0);
        if (mods & MOD_SHIFT)   SendKey(VK_SHIFT, 0);
        if (mods & MOD_WIN)     SendKey(VK_LWIN, 0);
    } else {
        if (mods & MOD_WIN)     SendKey(VK_LWIN, 1);
        if (mods & MOD_SHIFT)   SendKey(VK_SHIFT, 1);
        if (mods & MOD_ALT)     SendKey(VK_MENU, 1);
        if (mods & MOD_CONTROL) SendKey(VK_CONTROL, 1);
    }
}

static void Press(const Cfg *c, int up) {
    if (c->isKey) SendKey(c->vk, up);
    else SendMouse(c->button, up);
}

// точное ожидание: 0 — если нажали стоп
static int WaitUntil(double t, int stoppable) {
    for (;;) {
        double rem = t - Now();
        if (rem <= 0) return !stoppable || WaitForSingleObject(g_stopEvt, 0) != WAIT_OBJECT_0;
        if (rem > 0.0025) {
            DWORD ms = (DWORD)((rem - 0.0018) * 1000.0);
            if (ms < 1) ms = 1;
            if (stoppable) { if (WaitForSingleObject(g_stopEvt, ms) == WAIT_OBJECT_0) return 0; }
            else Sleep(ms);
        } else {
            if (stoppable && WaitForSingleObject(g_stopEvt, 0) == WAIT_OBJECT_0) return 0;
            Sleep(0);
        }
    }
}

static void DoClick(const Cfg *c) {
    int n = c->type == TYPE_DOUBLE ? 2 : 1;
    if (!c->isKey && c->fixed) SetCursorPos(c->x, c->y);
    if (c->isKey) Mods(c->mods, 0);
    for (int i = 0; i < n; ++i) {
        Press(c, 0);
        if (c->hold > 0) WaitUntil(Now() + c->hold, 0);   // отпускаем всегда, даже при стопе
        Press(c, 1);
        if (i + 1 < n && c->hold > 0) WaitUntil(Now() + c->hold, 0);
    }
    if (c->isKey) Mods(c->mods, 1);
}

static DWORD WINAPI Worker(LPVOID p) {
    (void)p;
    Cfg c = g_cfg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    double start = Now();
    double end = c.duration > 0 ? start + c.duration : 0;

    if (c.type == TYPE_HOLD) {
        if (!c.isKey && c.fixed) SetCursorPos(c.x, c.y);
        if (c.isKey) Mods(c.mods, 0);
        Press(&c, 0);
        InterlockedExchange(&g_count, 1);
        if (end > 0) WaitUntil(end, 1);
        else WaitForSingleObject(g_stopEvt, INFINITE);
        Press(&c, 1);
        if (c.isKey) Mods(c.mods, 1);
    } else {
        double next = start;
        for (;;) {
            if (WaitForSingleObject(g_stopEvt, 0) == WAIT_OBJECT_0) break;
            if (end > 0 && Now() >= end) break;
            DoClick(&c);
            LONG n = InterlockedIncrement(&g_count);
            if (c.times && n >= c.times) break;
            double d = c.interval;
            if (c.rnd > 0) d += (Rnd01() * 2.0 - 1.0) * c.rnd;
            if (d < 0.001) d = 0.001;
            next += d;
            double tn = Now();
            if (next < tn - 0.05) next = tn;      // не догонять пачкой после подвисания
            if (end > 0 && next > end) { WaitUntil(end, 1); break; }
            if (!WaitUntil(next, 1)) break;
        }
    }
    PostMessageW(g_hwnd, WM_APP_STOPPED, 0, 0);
    return 0;
}

// ---------------- перехват клавиатуры и мыши (свой поток) ----------------
static void HotkeyEvent(UINT vk, int down, int *swallow) {
    if (vk != g_hkVk) return;
    if (down) {
        if (g_hkDown) { *swallow = 1; return; }              // автоповтор
        if ((CurMods() & g_hkMods) != g_hkMods) return;
        g_hkDown = 1; *swallow = 1;
        PostMessageW(g_hwnd, WM_APP_HKDOWN, 0, 0);
    } else if (g_hkDown) {
        g_hkDown = 0; *swallow = 1;
        PostMessageW(g_hwnd, WM_APP_HKUP, 0, 0);
    }
}

static LRESULT CALLBACK KbProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;
        if (!(k->flags & LLKHF_INJECTED)) {
            int down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
            UINT vk = k->vkCode;
            if (!down && g_swallowUp == vk) { g_swallowUp = 0; return 1; }
            if (g_capture) {
                if (down && !IsModifierVk(vk)) {
                    g_swallowUp = vk;
                    PostMessageW(g_hwnd, WM_APP_CAPTURED, vk, CurMods());
                    return 1;
                }
            } else {
                if (down && vk == VK_ESCAPE && g_escStop && g_running && g_hkVk != VK_ESCAPE)
                    PostMessageW(g_hwnd, WM_APP_ESC, 0, 0);
                int sw = 0;
                HotkeyEvent(vk, down, &sw);
                if (sw) return 1;
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

static LRESULT CALLBACK MsProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)lp;
        if (!(m->flags & LLMHF_INJECTED)) {
            UINT vk = 0; int down = 0;
            switch (wp) {
            case WM_LBUTTONDOWN: vk = VK_LBUTTON; down = 1; break;
            case WM_LBUTTONUP:   vk = VK_LBUTTON; break;
            case WM_RBUTTONDOWN: vk = VK_RBUTTON; down = 1; break;
            case WM_RBUTTONUP:   vk = VK_RBUTTON; break;
            case WM_MBUTTONDOWN: vk = VK_MBUTTON; down = 1; break;
            case WM_MBUTTONUP:   vk = VK_MBUTTON; break;
            case WM_XBUTTONDOWN: vk = HIWORD(m->mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; down = 1; break;
            case WM_XBUTTONUP:   vk = HIWORD(m->mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
            }
            if (vk) {
                if (!down && g_swallowUp == vk) {
                    g_swallowUp = 0;
                    if (g_picking) { g_picking = 0; PostMessageW(g_hwnd, WM_APP_PICKDONE, 0, 0); }
                    return 1;
                }
                if (g_picking && down && vk != VK_XBUTTON1 && vk != VK_XBUTTON2) {
                    g_swallowUp = vk;
                    PostMessageW(g_hwnd, WM_APP_PICKED, (WPARAM)m->pt.x, (LPARAM)m->pt.y);
                    return 1;
                }
                if (g_capture) {
                    if (g_capture == 1 && down && IsMouseVk(vk)) {
                        g_swallowUp = vk;
                        PostMessageW(g_hwnd, WM_APP_CAPTURED, vk, CurMods());
                        return 1;
                    }
                } else if (IsMouseVk(vk)) {
                    int sw = 0;
                    HotkeyEvent(vk, down, &sw);
                    if (sw) return 1;
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

static DWORD WINAPI HookThread(LPVOID p) {
    (void)p;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    HHOOK kb = SetWindowsHookExW(WH_KEYBOARD_LL, KbProc, g_inst, 0);
    HHOOK ms = SetWindowsHookExW(WH_MOUSE_LL, MsProc, g_inst, 0);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {}
    if (kb) UnhookWindowsHookEx(kb);
    if (ms) UnhookWindowsHookEx(ms);
    return 0;
}


// ---------------- язык интерфейса ----------------
static int DetectEnglish(void) {
    LANGID l = PRIMARYLANGID(GetUserDefaultUILanguage());
    return !(l == LANG_RUSSIAN || l == LANG_BELARUSIAN || l == LANG_KAZAK || l == LANG_KYRGYZ);
}

static void FillCombo(int id, const WCHAR *const *items, int n) {
    int sel = ComboSel(id);
    SendDlgItemMessageW(g_hwnd, id, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < n; ++i) SendDlgItemMessageW(g_hwnd, id, CB_ADDSTRING, 0, (LPARAM)items[i]);
    SendDlgItemMessageW(g_hwnd, id, CB_SETCURSEL, sel < 0 ? 0 : sel, 0);
}

static void FillCombos(void) {
    const WCHAR *btns[] = {T(L"Левая", L"Left"), T(L"Правая", L"Right"), T(L"Средняя", L"Middle")};
    const WCHAR *types[] = {T(L"Одинарный", L"Single"), T(L"Двойной", L"Double"), T(L"Зажать", L"Hold down")};
    const WCHAR *acts[] = {T(L"Нажал — вкл/выкл", L"Press to toggle"), T(L"Пока держу", L"Hold to click")};
    FillCombo(IDC_BTN, btns, 3);
    FillCombo(IDC_TYPE, types, 3);
    FillCombo(IDC_ACTIVATION, acts, 2);
}

static const struct { int id; const WCHAR *ru, *en; } kTexts[] = {
    {IDC_G_SPEED,    L"Скорость", L"Speed"},
    {IDC_R_INTERVAL, L"Интервал:", L"Interval:"},
    {IDC_R_CPS,      L"Кликов в сек:", L"Clicks/sec:"},
    {IDC_L_H,        L"ч", L"h"},
    {IDC_L_M,        L"мин", L"min"},
    {IDC_L_S,        L"сек", L"sec"},
    {IDC_L_MS,       L"мс", L"ms"},
    {IDC_RAND,       L"Случайный разброс ±", L"Random offset ±"},
    {IDC_L_RANDMS,   L"мс", L"ms"},
    {IDC_L_HOLD,     L"Удержание:", L"Hold time:"},
    {IDC_L_HOLDHINT, L"мс   (игра не видит клики? поставьте 20–50)", L"ms   (game ignores clicks? try 20–50)"},
    {IDC_G_ACTION,   L"Действие", L"Action"},
    {IDC_R_MOUSE,    L"Мышь", L"Mouse"},
    {IDC_R_KEY,      L"Клавиша", L"Key"},
    {IDC_L_TYPE,     L"Тип:", L"Type:"},
    {IDC_G_REPEAT,   L"Повтор", L"Repeat"},
    {IDC_R_TIMES,    L"Повторить", L"Repeat"},
    {IDC_R_DUR,      L"В течение", L"For"},
    {IDC_R_UNTIL,    L"До остановки", L"Until stopped"},
    {IDC_L_TIMES,    L"раз", L"times"},
    {IDC_L_DUR,      L"сек", L"sec"},
    {IDC_G_POS,      L"Позиция курсора (для мыши)", L"Cursor position (mouse only)"},
    {IDC_R_CUR,      L"Текущая", L"Current"},
    {IDC_R_FIX,      L"Фиксир.", L"Fixed"},
    {IDC_PICK,       L"Выбрать точку", L"Pick point"},
    {IDC_G_START,    L"Запуск", L"Start / stop"},
    {IDC_L_HK,       L"Клавиша:", L"Hotkey:"},
    {IDC_ESC,        L"Esc — аварийный стоп", L"Esc = emergency stop"},
    {IDC_SOUND,      L"Звук", L"Sound"},
    {IDC_TOPMOST,    L"Поверх всех окон", L"Always on top"},
    {IDC_ADMIN,      L"Запуск от админа", L"Run as admin"},
    {IDC_LANG,       L"English", L"Русский"},
};

static void UpdateLabels(void);
static void UpdateHint(void);
static void SetTitle(void);

static void ApplyLanguage(void) {
    for (unsigned i = 0; i < sizeof(kTexts) / sizeof(kTexts[0]); ++i)
        SetDlgItemTextW(g_hwnd, kTexts[i].id, g_en ? kTexts[i].en : kTexts[i].ru);
    FillCombos();
    UpdateLabels();
    UpdateHint();
    SetTitle();
    if (!g_running && !g_capture && !g_picking) SetDlgItemTextW(g_hwnd, IDC_STATUS, T(L"Остановлено", L"Stopped"));
}

// ---------------- настройки ----------------
static void IniPath(void) {
    WCHAR dir[MAX_PATH];
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    WCHAR *s = wcsrchr(dir, L'\\'); if (s) *s = 0;
    swprintf(g_ini, MAX_PATH, L"%ls\\autoclicker.ini", dir);
    HANDLE h = CreateFileW(g_ini, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return; }
    WCHAR app[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH)) {
        swprintf(dir, MAX_PATH, L"%ls\\AutoClicker", app);
        CreateDirectoryW(dir, NULL);
        swprintf(g_ini, MAX_PATH, L"%ls\\autoclicker.ini", dir);
    }
}

static void LoadText(const WCHAR *k, int id, const WCHAR *def) {
    WCHAR b[64]; GetPrivateProfileStringW(L"main", k, def, b, 64, g_ini);
    SetDlgItemTextW(g_hwnd, id, b);
}
static int LoadInt(const WCHAR *k, int def) { return (int)GetPrivateProfileIntW(L"main", k, def, g_ini); }
static void SaveText(const WCHAR *k, int id) {
    WCHAR b[64]; GetDlgItemTextW(g_hwnd, id, b, 64);
    WritePrivateProfileStringW(L"main", k, b, g_ini);
}
static void SaveInt(const WCHAR *k, int v) {
    WCHAR b[32]; swprintf(b, 32, L"%d", v);
    WritePrivateProfileStringW(L"main", k, b, g_ini);
}

static void LoadSettings(void) {
    LoadText(L"h", IDC_H, L"0"); LoadText(L"m", IDC_M, L"0");
    LoadText(L"s", IDC_S, L"0"); LoadText(L"ms", IDC_MS, L"100");
    LoadText(L"cps", IDC_CPS, L"10"); LoadText(L"rand_ms", IDC_RANDMS, L"40");
    LoadText(L"hold_ms", IDC_HOLDMS, L"0");
    LoadText(L"times", IDC_TIMES, L"100"); LoadText(L"duration", IDC_DUR, L"60");
    LoadText(L"x", IDC_X, L"0"); LoadText(L"y", IDC_Y, L"0");
    CheckRadioButton(g_hwnd, IDC_R_INTERVAL, IDC_R_CPS, LoadInt(L"cps_mode", 0) ? IDC_R_CPS : IDC_R_INTERVAL);
    CheckDlgButton(g_hwnd, IDC_RAND, LoadInt(L"rand", 0) ? BST_CHECKED : BST_UNCHECKED);
    CheckRadioButton(g_hwnd, IDC_R_MOUSE, IDC_R_KEY, LoadInt(L"key_mode", 0) ? IDC_R_KEY : IDC_R_MOUSE);
    SendDlgItemMessageW(g_hwnd, IDC_BTN, CB_SETCURSEL, LoadInt(L"button", 0) % 3, 0);
    SendDlgItemMessageW(g_hwnd, IDC_TYPE, CB_SETCURSEL, LoadInt(L"type", 0) % 3, 0);
    int rep = LoadInt(L"repeat", 2) % 3;
    CheckRadioButton(g_hwnd, IDC_R_TIMES, IDC_R_UNTIL, IDC_R_TIMES + rep);
    CheckRadioButton(g_hwnd, IDC_R_CUR, IDC_R_FIX, LoadInt(L"fixed", 0) ? IDC_R_FIX : IDC_R_CUR);
    g_activation = LoadInt(L"activation", 0) ? 1 : 0;
    SendDlgItemMessageW(g_hwnd, IDC_ACTIVATION, CB_SETCURSEL, g_activation, 0);
    CheckDlgButton(g_hwnd, IDC_ESC, LoadInt(L"esc_stop", 1) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, IDC_SOUND, LoadInt(L"sound", 0) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(g_hwnd, IDC_TOPMOST, LoadInt(L"topmost", 0) ? BST_CHECKED : BST_UNCHECKED);
    g_escStop = IsChecked(IDC_ESC);
    UINT hv = LoadInt(L"hk_vk", VK_F6), hm = LoadInt(L"hk_mods", 0);
    g_hkVk = hv ? hv : VK_F6; g_hkMods = hm;
    g_actVk = LoadInt(L"act_vk", VK_SPACE); g_actMods = LoadInt(L"act_mods", 0);
    if (!g_actVk) g_actVk = VK_SPACE;
}

static void SaveSettings(void) {
    SaveText(L"h", IDC_H); SaveText(L"m", IDC_M); SaveText(L"s", IDC_S); SaveText(L"ms", IDC_MS);
    SaveText(L"cps", IDC_CPS); SaveText(L"rand_ms", IDC_RANDMS); SaveText(L"hold_ms", IDC_HOLDMS);
    SaveText(L"times", IDC_TIMES); SaveText(L"duration", IDC_DUR);
    SaveText(L"x", IDC_X); SaveText(L"y", IDC_Y);
    SaveInt(L"cps_mode", IsChecked(IDC_R_CPS));
    SaveInt(L"rand", IsChecked(IDC_RAND));
    SaveInt(L"key_mode", IsChecked(IDC_R_KEY));
    SaveInt(L"button", ComboSel(IDC_BTN));
    SaveInt(L"type", ComboSel(IDC_TYPE));
    SaveInt(L"repeat", IsChecked(IDC_R_TIMES) ? 0 : IsChecked(IDC_R_DUR) ? 1 : 2);
    SaveInt(L"fixed", IsChecked(IDC_R_FIX));
    SaveInt(L"activation", g_activation);
    SaveInt(L"esc_stop", IsChecked(IDC_ESC));
    SaveInt(L"sound", IsChecked(IDC_SOUND));
    SaveInt(L"topmost", IsChecked(IDC_TOPMOST));
    SaveInt(L"hk_vk", g_hkVk); SaveInt(L"hk_mods", g_hkMods);
    SaveInt(L"act_vk", g_actVk); SaveInt(L"act_mods", g_actMods);
    SaveInt(L"lang", g_langSetting);
}

// ---------------- интерфейс ----------------
static double GetIntervalSec(int *ok) {
    *ok = 1;
    if (IsChecked(IDC_R_CPS)) {
        double cps = GetNum(IDC_CPS);
        if (cps <= 0) { *ok = 0; return 0; }
        return 1.0 / cps;
    }
    double v = GetNum(IDC_H) * 3600 + GetNum(IDC_M) * 60 + GetNum(IDC_S) + GetNum(IDC_MS) / 1000.0;
    if (v < 0) { *ok = 0; return 0; }
    return v;
}

static void UpdateHint(void) {
    int ok; double iv = GetIntervalSec(&ok);
    WCHAR b[128];
    if (ComboSel(IDC_TYPE) == TYPE_HOLD) wcscpy(b, T(L"в режиме «Зажать» не используется", L"not used in Hold down mode"));
    else if (!ok) wcscpy(b, T(L"проверьте числа", L"check the numbers"));
    else {
        if (iv < 0.001) iv = 0.001;
        swprintf(b, 128, T(L"≈ %.4g кл/сек  (интервал %.4g мс)", L"≈ %.4g clicks/s  (interval %.4g ms)"), 1.0 / iv, iv * 1000.0);
    }
    SetDlgItemTextW(g_hwnd, IDC_HINT, b);
}

static void HotkeyText(WCHAR *b, int n) { KeyName(g_hkVk, g_hkMods, b, n); }

static void UpdateLabels(void) {
    WCHAR hk[96], b[160];
    HotkeyText(hk, 96);
    const WCHAR *hint = g_activation ? T(L"держать", L"hold") : L"";
    if (g_activation) {
        swprintf(b, 160, T(L"Старт (%ls: %ls)", L"Start (%ls: %ls)"), hint, hk); SetDlgItemTextW(g_hwnd, IDC_START, b);
        swprintf(b, 160, T(L"Стоп (отпустить %ls)", L"Stop (release %ls)"), hk);  SetDlgItemTextW(g_hwnd, IDC_STOP, b);
    } else {
        swprintf(b, 160, T(L"Старт (%ls)", L"Start (%ls)"), hk); SetDlgItemTextW(g_hwnd, IDC_START, b);
        swprintf(b, 160, T(L"Стоп (%ls)", L"Stop (%ls)"), hk);  SetDlgItemTextW(g_hwnd, IDC_STOP, b);
    }
    SetDlgItemTextW(g_hwnd, IDC_HKBTN, g_capture == 1 ? T(L"Нажмите…", L"Press…") : hk);
    if (g_capture == 2) SetDlgItemTextW(g_hwnd, IDC_KEYBTN, T(L"Нажмите…", L"Press…"));
    else { KeyName(g_actVk, g_actMods, b, 160); SetDlgItemTextW(g_hwnd, IDC_KEYBTN, b); }
}

static void En(int id, BOOL on) { EnableWindow(GetDlgItem(g_hwnd, id), on); }

static void UpdateStates(void) {
    BOOL idle = !g_running;
    BOOL iv = IsChecked(IDC_R_INTERVAL), key = IsChecked(IDC_R_KEY);
    BOOL hold = ComboSel(IDC_TYPE) == TYPE_HOLD;
    if (hold && IsChecked(IDC_R_TIMES)) CheckRadioButton(g_hwnd, IDC_R_TIMES, IDC_R_UNTIL, IDC_R_UNTIL);
    int ids1[] = {IDC_R_MOUSE, IDC_R_KEY, IDC_TYPE, IDC_R_DUR, IDC_R_UNTIL, IDC_HKBTN, IDC_ACTIVATION};
    for (unsigned i = 0; i < sizeof(ids1) / sizeof(ids1[0]); ++i) En(ids1[i], idle);
    En(IDC_R_INTERVAL, idle && !hold); En(IDC_R_CPS, idle && !hold); En(IDC_RAND, idle && !hold);
    En(IDC_H, idle && iv && !hold); En(IDC_M, idle && iv && !hold);
    En(IDC_S, idle && iv && !hold); En(IDC_MS, idle && iv && !hold);
    En(IDC_CPS, idle && !iv && !hold);
    En(IDC_RANDMS, idle && !hold && IsChecked(IDC_RAND));
    En(IDC_HOLDMS, idle && !hold);
    En(IDC_BTN, idle && !key);
    En(IDC_KEYBTN, idle && key);
    En(IDC_R_TIMES, idle && !hold);
    En(IDC_TIMES, idle && !hold && IsChecked(IDC_R_TIMES));
    En(IDC_DUR, idle && IsChecked(IDC_R_DUR));
    En(IDC_R_CUR, idle && !key); En(IDC_R_FIX, idle && !key);
    BOOL fx = idle && !key && IsChecked(IDC_R_FIX);
    En(IDC_PICK, fx); En(IDC_X, fx); En(IDC_Y, fx);
    En(IDC_START, idle);
    En(IDC_STOP, !idle);
}

static void SetStatus(const WCHAR *s) { SetDlgItemTextW(g_hwnd, IDC_STATUS, s); }
static void Err(const WCHAR *s) { MessageBoxW(g_hwnd, s, APP_TITLE, MB_ICONERROR); }

static void ApplyTopmost(void) {
    SetWindowPos(g_hwnd, IsChecked(IDC_TOPMOST) ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void SetTitle(void) {
    WCHAR b[96];
    if (g_running) swprintf(b, 96, T(L"● РАБОТАЕТ — %ls", L"● RUNNING — %ls"), APP_TITLE);
    else swprintf(b, 96, L"%ls%ls", APP_TITLE, g_elevated ? T(L" (администратор)", L" (admin)") : L"");
    SetWindowTextW(g_hwnd, b);
}

static void Start(void) {
    if (g_running || g_capture || g_picking) return;
    int ok; double iv = GetIntervalSec(&ok);
    Cfg c = {0};
    c.type = ComboSel(IDC_TYPE);
    if (c.type < 0 || c.type > 2) c.type = 0;
    if (!ok && c.type != TYPE_HOLD) { Err(T(L"Проверьте интервал / количество кликов в секунду.", L"Check the interval / clicks per second.")); return; }
    c.interval = iv < 0.001 ? 0.001 : iv;
    c.rnd = IsChecked(IDC_RAND) ? GetNum(IDC_RANDMS) / 1000.0 : 0;
    if (c.rnd < 0) c.rnd = 0;
    c.hold = GetNum(IDC_HOLDMS) / 1000.0;
    if (c.hold < 0) c.hold = 0;
    if (c.hold > 10) { Err(T(L"Удержание клика слишком большое (максимум 10000 мс).", L"Hold time is too long (max 10000 ms).")); return; }
    if (IsChecked(IDC_R_TIMES) && c.type != TYPE_HOLD) {
        c.times = (LONG)GetNum(IDC_TIMES);
        if (c.times < 1) { Err(T(L"Количество повторов должно быть не меньше 1.", L"Repeat count must be at least 1.")); return; }
    }
    if (IsChecked(IDC_R_DUR)) {
        c.duration = GetNum(IDC_DUR);
        if (c.duration <= 0) { Err(T(L"Время работы должно быть больше 0 секунд.", L"Duration must be greater than 0 seconds.")); return; }
    }
    c.isKey = IsChecked(IDC_R_KEY);
    c.button = ComboSel(IDC_BTN);
    if (c.button < 0 || c.button > 2) c.button = 0;
    c.vk = g_actVk; c.mods = g_actMods;
    if (!c.isKey && IsChecked(IDC_R_FIX)) { c.fixed = 1; c.x = (int)GetNum(IDC_X); c.y = (int)GetNum(IDC_Y); }
    if (c.isKey && c.vk == g_hkVk) {
        Err(T(L"Нажимаемая клавиша совпадает с клавишей запуска.", L"The key to press is the same as the start/stop hotkey.")); return;
    }
    if (!c.isKey && c.button == 2 && g_hkVk == VK_MBUTTON) {
        Err(T(L"Нельзя кликать колёсиком, когда оно же назначено клавишей запуска.", L"Can't click the middle button while it is also the start/stop hotkey.")); return;
    }
    SaveSettings();
    g_cfg = c;
    g_count = 0;
    g_startTime = Now();
    ResetEvent(g_stopEvt);
    g_running = 1;
    if (IsChecked(IDC_SOUND)) Beep(1200, 40);
    if (g_thread) CloseHandle(g_thread);
    g_thread = CreateThread(NULL, 0, Worker, NULL, 0, NULL);
    UpdateStates();
    SetTitle();
}

static void Stop(void) { if (g_running) SetEvent(g_stopEvt); }

static void BeginCapture(int what) {
    if (g_running || g_picking) return;
    if (g_capture == what) { g_capture = 0; UpdateLabels(); SetStatus(T(L"Отменено", L"Cancelled")); return; }
    g_capture = what;
    UpdateLabels();
    SetStatus(what == 1 ? T(L"Нажмите клавишу, колёсико или боковую кнопку мыши", L"Press a key, the mouse wheel or a side mouse button")
                        : T(L"Нажмите клавишу (можно с Ctrl/Alt/Shift)", L"Press a key (Ctrl/Alt/Shift allowed)"));
}

static void EndCapture(UINT vk, UINT mods) {
    int what = g_capture;
    g_capture = 0;
    if (what == 1) {
        if (IsChecked(IDC_R_KEY) && vk == g_actVk) {
            MessageBoxW(g_hwnd, T(L"Эта клавиша уже выбрана как нажимаемая. Выберите другую.", L"This key is already the key to press. Choose another one."), APP_TITLE, MB_ICONWARNING);
        } else { g_hkMods = mods; g_hkVk = vk; }
    } else if (what == 2) {
        if (IsMouseVk(vk)) { /* кнопки мыши выбираются в списке «Мышь» */ }
        else if (vk == g_hkVk)
            MessageBoxW(g_hwnd, T(L"Это клавиша запуска. Выберите другую.", L"This is the start/stop hotkey. Choose another one."), APP_TITLE, MB_ICONWARNING);
        else { g_actVk = vk; g_actMods = mods; }
    }
    g_hkDown = 0;
    UpdateLabels();
    SetStatus(T(L"Остановлено", L"Stopped"));
    SaveSettings();
}

static BOOL IsElevated(void) {
    HANDLE tok; TOKEN_ELEVATION e; DWORD sz;
    BOOL r = FALSE;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
        if (GetTokenInformation(tok, TokenElevation, &e, sizeof(e), &sz)) r = e.TokenIsElevated != 0;
        CloseHandle(tok);
    }
    return r;
}

static void RestartAsAdmin(void) {
    WCHAR exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    Stop();
    if (g_thread) WaitForSingleObject(g_thread, 2000);
    SaveSettings();
    if (g_mutex) { CloseHandle(g_mutex); g_mutex = NULL; }
    HINSTANCE r = ShellExecuteW(g_hwnd, L"runas", exe, NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)r > 32) { PostMessageW(g_hwnd, WM_CLOSE, 0, 0); return; }
    g_mutex = CreateMutexW(NULL, TRUE, L"AutoClicker_SingleInstance_7f3a");
}

// ---------------- окно ----------------
static INT_PTR CALLBACK DlgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG: {
        g_hwnd = h;
        HICON ic = LoadIconW(g_inst, MAKEINTRESOURCEW(IDI_APP));
        SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)ic);
        SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)ic);
        g_langSetting = LoadInt(L"lang", 0) % 3;
        g_en = g_langSetting == 0 ? DetectEnglish() : g_langSetting == 2;
        FillCombos();
        LoadSettings();
        ApplyLanguage();
        g_elevated = IsElevated();
        if (g_elevated) ShowWindow(GetDlgItem(h, IDC_ADMIN), SW_HIDE);
        UpdateLabels();
        UpdateHint();
        UpdateStates();
        ApplyTopmost();
        SetTitle();
        g_hookThread = CreateThread(NULL, 0, HookThread, NULL, 0, &g_hookTid);
        SetTimer(h, TIMER_STATUS, 100, NULL);
        return TRUE;
    }
    case WM_APP_HKDOWN:
        if (g_capture) return TRUE;
        if (g_activation == 1) Start();
        else { if (g_running) Stop(); else Start(); }
        return TRUE;
    case WM_APP_HKUP:
        if (g_activation == 1) Stop();
        return TRUE;
    case WM_APP_ESC:
        Stop();
        return TRUE;
    case WM_TIMER:
        if (g_running) {
            WCHAR hk[96], b[200]; HotkeyText(hk, 96);
            if (g_cfg.type == TYPE_HOLD)
                swprintf(b, 200, T(L"Зажато · %.1f с", L"Holding · %.1f s"), Now() - g_startTime);
            else
                swprintf(b, 200, T(L"Работает · выполнено: %ld · %.1f с", L"Running · done: %ld · %.1f s"), g_count, Now() - g_startTime);
            SetStatus(b);
        }
        return TRUE;
    case WM_APP_STOPPED: {
        if (g_thread) { WaitForSingleObject(g_thread, 1000); CloseHandle(g_thread); g_thread = NULL; }
        g_running = 0;
        WCHAR b[120];
        double t = Now() - g_startTime;
        if (g_cfg.type == TYPE_HOLD) swprintf(b, 120, T(L"Остановлено · было зажато %.1f с", L"Stopped · held for %.1f s"), t);
        else swprintf(b, 120, T(L"Остановлено · выполнено: %ld за %.1f с", L"Stopped · done: %ld in %.1f s"), g_count, t);
        SetStatus(b);
        if (IsChecked(IDC_SOUND)) Beep(700, 40);
        UpdateStates();
        SetTitle();
        return TRUE;
    }
    case WM_APP_CAPTURED:
        if (g_capture) EndCapture((UINT)wp, (UINT)lp);
        return TRUE;
    case WM_APP_PICKED: {
        SetNum(IDC_X, (double)(int)wp); SetNum(IDC_Y, (double)(int)lp);
        CheckRadioButton(h, IDC_R_CUR, IDC_R_FIX, IDC_R_FIX);
        WCHAR b[80]; swprintf(b, 80, T(L"Точка выбрана: %d, %d", L"Point selected: %d, %d"), (int)wp, (int)lp); SetStatus(b);
        return TRUE;
    }
    case WM_APP_PICKDONE:
        ShowWindow(h, SW_RESTORE);
        SetForegroundWindow(h);
        UpdateStates();
        SaveSettings();
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wp), ev = HIWORD(wp);
        switch (id) {
        case IDC_START: Start(); break;
        case IDC_STOP:  Stop();  break;
        case IDC_HKBTN: BeginCapture(1); break;
        case IDC_KEYBTN: BeginCapture(2); break;
        case IDC_ADMIN: RestartAsAdmin(); break;
        case IDC_LANG:
            g_en = !g_en;
            g_langSetting = g_en ? 2 : 1;
            ApplyLanguage();
            SaveSettings();
            break;
        case IDC_PICK:
            if (!g_picking && !g_running) {
                g_picking = 1;
                SetStatus(T(L"Кликните в нужное место экрана…", L"Click the spot on the screen…"));
                ShowWindow(h, SW_MINIMIZE);
            }
            break;
        case IDC_H: case IDC_M: case IDC_S: case IDC_MS: case IDC_CPS:
            if (ev == EN_CHANGE) UpdateHint();
            break;
        case IDC_TYPE:
            if (ev == CBN_SELCHANGE) { UpdateStates(); UpdateHint(); }
            break;
        case IDC_ACTIVATION:
            if (ev == CBN_SELCHANGE) { g_activation = ComboSel(IDC_ACTIVATION) == 1; UpdateLabels(); SaveSettings(); }
            break;
        case IDC_ESC:     g_escStop = IsChecked(IDC_ESC); break;
        case IDC_TOPMOST: ApplyTopmost(); break;
        case IDC_R_INTERVAL: case IDC_R_CPS: case IDC_RAND: case IDC_R_MOUSE: case IDC_R_KEY:
        case IDC_R_TIMES: case IDC_R_DUR: case IDC_R_UNTIL: case IDC_R_CUR: case IDC_R_FIX:
            if (ev == BN_CLICKED) { UpdateStates(); UpdateHint(); }
            break;
        }
        return TRUE;
    }
    case WM_CLOSE:
        Stop();
        if (g_thread) WaitForSingleObject(g_thread, 2000);
        if (g_hookTid) PostThreadMessageW(g_hookTid, WM_QUIT, 0, 0);
        if (g_hookThread) WaitForSingleObject(g_hookThread, 1000);
        SaveSettings();
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hPrev; (void)cmd; (void)show;
    g_inst = hInst;
    // при перезапуске от администратора старая копия может ещё закрываться — немного подождём
    for (int i = 0; i < 20; ++i) {
        g_mutex = CreateMutexW(NULL, TRUE, L"AutoClicker_SingleInstance_7f3a");
        if (GetLastError() != ERROR_ALREADY_EXISTS) break;
        CloseHandle(g_mutex); g_mutex = NULL;
        if (i == 19) {
            const WCHAR *titles[] = {L"Автокликер", L"Автокликер (администратор)", L"AutoClicker", L"AutoClicker (admin)"};
            HWND w = NULL;
            for (int k = 0; k < 4 && !w; ++k) w = FindWindowW(L"#32770", titles[k]);
            if (w) { ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
            return 0;
        }
        Sleep(100);
    }
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_freq = (double)f.QuadPart;
    LARGE_INTEGER t; QueryPerformanceCounter(&t); g_rng = (unsigned long long)t.QuadPart * 2654435761ULL | 1;
    timeBeginPeriod(1);
    g_stopEvt = CreateEventW(NULL, TRUE, FALSE, NULL);
    IniPath();
    DialogBoxParamW(hInst, MAKEINTRESOURCEW(IDD_MAIN), NULL, DlgProc, 0);
    timeEndPeriod(1);
    if (g_mutex) CloseHandle(g_mutex);
    return 0;
}
