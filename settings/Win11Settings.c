/* Win11Settings.exe - taskbar style / theme switcher for the patched Wine explorer.
 * Writes HKCU\Software\Win11Shell\Taskbar and tells the running taskbar to reload.
 * Build: x86_64-w64-mingw32-gcc -municode -mwindows -O2 -o Win11Settings.exe Win11Settings.c -ladvapi32
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

#define ID_WIN11   201
#define ID_WIN10   202
#define ID_CLASSIC 203
#define ID_DARK    204
#define ID_HEIGHT  205
#define ID_APPLY   206
#define ID_WT_KEEP 207
#define ID_WT_LIGHT 208
#define ID_WT_DARK 209
#define ID_METRICS 210
#define W11_MSG_RELOAD (WM_USER + 2)

static HWND hRad[3], hDark, hHeight, hStatus, hWT[3], hMetrics;
static const WCHAR *KEY = L"Software\\Win11Shell\\Taskbar";

static DWORD GetVal(HKEY k, const WCHAR *n, DWORD def)
{
    DWORD t, v, sz = sizeof v;
    if (RegQueryValueExW(k, n, NULL, &t, (BYTE *)&v, &sz) || t != REG_DWORD) return def;
    return v;
}

static void SetVal(HKEY k, const WCHAR *n, DWORD v) { RegSetValueExW(k, n, 0, REG_DWORD, (BYTE *)&v, sizeof v); }

static void Load(void)
{
    HKEY k;
    DWORD style = 0, dark = 1, height = 0;
    WCHAR b[16];
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, KEY, 0, KEY_READ, &k)) {
        style = GetVal(k, L"Style", 0); dark = GetVal(k, L"Dark", 1); height = GetVal(k, L"Height", 0);
        RegCloseKey(k);
    }
    if (style > 2) style = 0;
    {
        DWORD wt = 0, met = 0;
        if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Win11Shell\\Window", 0, KEY_READ, &k)) {
            wt = GetVal(k, L"Theme", 0); met = GetVal(k, L"Metrics", 0);
            RegCloseKey(k);
        }
        if (wt > 2) wt = 0;
        SendMessageW(hWT[wt], BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(hMetrics, BM_SETCHECK, met ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    SendMessageW(hRad[style], BM_SETCHECK, BST_CHECKED, 0);
    SendMessageW(hDark, BM_SETCHECK, dark ? BST_CHECKED : BST_UNCHECKED, 0);
    swprintf(b, 16, L"%lu", height);
    SetWindowTextW(hHeight, b);
}

/* Window colours: applied through the documented system-colour/metrics APIs, so the stock
 * Wine win32u/user32 draw them (no DLL replacement needed). */
static const struct { int idx; const WCHAR *name; COLORREF dark, light; } PAL[] = {
    { COLOR_ACTIVECAPTION,         L"ActiveTitle",          RGB(32,32,32),    RGB(243,243,243) },
    { COLOR_GRADIENTACTIVECAPTION, L"GradientActiveTitle",  RGB(32,32,32),    RGB(243,243,243) },
    { COLOR_INACTIVECAPTION,       L"InactiveTitle",        RGB(43,43,43),    RGB(250,250,250) },
    { COLOR_GRADIENTINACTIVECAPTION, L"GradientInactiveTitle", RGB(43,43,43), RGB(250,250,250) },
    { COLOR_CAPTIONTEXT,           L"TitleText",            RGB(255,255,255), RGB(0,0,0) },
    { COLOR_INACTIVECAPTIONTEXT,   L"InactiveTitleText",    RGB(150,150,150), RGB(110,110,110) },
    { COLOR_WINDOW,                L"Window",               RGB(32,32,32),    RGB(255,255,255) },
    { COLOR_WINDOWTEXT,            L"WindowText",           RGB(255,255,255), RGB(0,0,0) },
    { COLOR_WINDOWFRAME,           L"WindowFrame",          RGB(70,70,70),    RGB(200,200,200) },
    { COLOR_ACTIVEBORDER,          L"ActiveBorder",         RGB(70,70,70),    RGB(200,200,200) },
    { COLOR_INACTIVEBORDER,        L"InactiveBorder",       RGB(55,55,55),    RGB(220,220,220) },
    { COLOR_MENU,                  L"Menu",                 RGB(43,43,43),    RGB(249,249,249) },
    { COLOR_MENUBAR,               L"MenuBar",              RGB(32,32,32),    RGB(243,243,243) },
    { COLOR_MENUTEXT,              L"MenuText",             RGB(255,255,255), RGB(0,0,0) },
    { COLOR_MENUHILIGHT,           L"MenuHilight",          RGB(0,120,212),   RGB(0,120,212) },
    { COLOR_BTNFACE,               L"ButtonFace",           RGB(45,45,45),    RGB(240,240,240) },
    { COLOR_BTNTEXT,               L"ButtonText",           RGB(255,255,255), RGB(0,0,0) },
    { COLOR_BTNSHADOW,             L"ButtonShadow",         RGB(90,90,90),    RGB(160,160,160) },
    { COLOR_BTNHIGHLIGHT,          L"ButtonHilight",        RGB(70,70,70),    RGB(255,255,255) },
    { COLOR_3DLIGHT,               L"ButtonLight",          RGB(60,60,60),    RGB(227,227,227) },
    { COLOR_3DDKSHADOW,            L"ButtonDkShadow",       RGB(20,20,20),    RGB(105,105,105) },
    { COLOR_GRAYTEXT,              L"GrayText",             RGB(140,140,140), RGB(109,109,109) },
    { COLOR_HIGHLIGHT,             L"Hilight",              RGB(0,120,212),   RGB(0,120,212) },
    { COLOR_HIGHLIGHTTEXT,         L"HilightText",          RGB(255,255,255), RGB(255,255,255) },
    { COLOR_APPWORKSPACE,          L"AppWorkSpace",         RGB(25,25,25),    RGB(230,230,230) },
};
#define NPAL ((int)(sizeof PAL / sizeof PAL[0]))

static void ApplyWindowTheme(BOOL dark, BOOL metrics)
{
    HKEY k;
    INT idx[64];
    COLORREF col[64];
    int i;

    if (!RegCreateKeyExW(HKEY_CURRENT_USER, L"Control Panel\\Colors", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
        for (i = 0; i < NPAL; i++) {
            WCHAR v[24];
            COLORREF c = dark ? PAL[i].dark : PAL[i].light;
            swprintf(v, 24, L"%u %u %u", GetRValue(c), GetGValue(c), GetBValue(c));
            RegSetValueExW(k, PAL[i].name, 0, REG_SZ, (BYTE *)v, (wcslen(v) + 1) * sizeof(WCHAR));
            idx[i] = PAL[i].idx;
            col[i] = c;
        }
        RegCloseKey(k);
        SetSysColors(NPAL, idx, col);                 /* live update + WM_SYSCOLORCHANGE */
    }
    if (metrics) {
        NONCLIENTMETRICSW ncm;
        ncm.cbSize = sizeof ncm;
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0)) {
            ncm.iCaptionHeight = 32;  ncm.iCaptionWidth = 32;
            ncm.iBorderWidth = 1;     ncm.iPaddedBorderWidth = 0;
            ncm.iScrollWidth = 14;    ncm.iScrollHeight = 14;
            ncm.iMenuHeight = 28;     ncm.iSmCaptionHeight = 24;
            SystemParametersInfoW(SPI_SETNONCLIENTMETRICS, sizeof ncm, &ncm, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        }
    }
    RedrawWindow(NULL, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
}

static void Apply(void)
{
    HKEY k;
    DWORD style = 0, h = 0;
    WCHAR b[16];
    HWND tray;
    int i;

    for (i = 0; i < 3; i++) if (SendMessageW(hRad[i], BM_GETCHECK, 0, 0) == BST_CHECKED) style = i;
    GetWindowTextW(hHeight, b, 16);
    h = wcstoul(b, NULL, 10);
    if (h && (h < 24 || h > 96)) {
        MessageBoxW(NULL, L"Height must be 0 (automatic) or between 24 and 96.", L"Win11 Settings", MB_ICONWARNING);
        return;
    }
    if (RegCreateKeyExW(HKEY_CURRENT_USER, KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
        SetWindowTextW(hStatus, L"Could not write registry.");
        return;
    }
    SetVal(k, L"Style", style);
    SetVal(k, L"Dark", SendMessageW(hDark, BM_GETCHECK, 0, 0) == BST_CHECKED);
    SetVal(k, L"Height", h);
    RegCloseKey(k);

    {
        DWORD wt = 0, met = SendMessageW(hMetrics, BM_GETCHECK, 0, 0) == BST_CHECKED;
        for (i = 0; i < 3; i++) if (SendMessageW(hWT[i], BM_GETCHECK, 0, 0) == BST_CHECKED) wt = i;
        if (!RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Win11Shell\\Window", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
            SetVal(k, L"Theme", wt); SetVal(k, L"Metrics", met);
            RegCloseKey(k);
        }
        if (wt) ApplyWindowTheme(wt == 2, met);        /* 0 = leave Wine's colours untouched */
    }

    tray = FindWindowW(L"Shell_TrayWnd", NULL);
    if (tray && PostMessageW(tray, W11_MSG_RELOAD, 0, 0))
        SetWindowTextW(hStatus, L"Applied. The taskbar reloaded.");
    else
        SetWindowTextW(hStatus, L"Saved. Taskbar not running; restart the container's explorer.");
}

static HWND Mk(HWND p, const WCHAR *cls, const WCHAR *t, DWORD st, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(0, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, w, h, p, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

static LRESULT CALLBACK WndProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE:
        Mk(w, L"STATIC", L"Taskbar style", 0, 14, 10, 300, 16, 0);
        hRad[0] = Mk(w, L"BUTTON", L"Windows 11 (centered, icons only)", BS_AUTORADIOBUTTON | WS_GROUP, 14, 30, 300, 20, ID_WIN11);
        hRad[1] = Mk(w, L"BUTTON", L"Windows 10 (left aligned, with titles)", BS_AUTORADIOBUTTON, 14, 52, 300, 20, ID_WIN10);
        hRad[2] = Mk(w, L"BUTTON", L"Classic Wine taskbar", BS_AUTORADIOBUTTON, 14, 74, 300, 20, ID_CLASSIC);
        hDark = Mk(w, L"BUTTON", L"Dark taskbar", BS_AUTOCHECKBOX, 14, 104, 200, 20, ID_DARK);
        Mk(w, L"STATIC", L"Height in px (0 = auto):", 0, 14, 134, 150, 16, 0);
        hHeight = Mk(w, L"EDIT", L"0", WS_BORDER | ES_NUMBER, 170, 131, 50, 22, ID_HEIGHT);
        Mk(w, L"STATIC", L"Window colours (title bars, menus, buttons)", 0, 14, 164, 320, 16, 0);
        hWT[0] = Mk(w, L"BUTTON", L"Leave unchanged", BS_AUTORADIOBUTTON | WS_GROUP, 14, 184, 300, 20, ID_WT_KEEP);
        hWT[1] = Mk(w, L"BUTTON", L"Light", BS_AUTORADIOBUTTON, 14, 206, 300, 20, ID_WT_LIGHT);
        hWT[2] = Mk(w, L"BUTTON", L"Dark", BS_AUTORADIOBUTTON, 14, 228, 300, 20, ID_WT_DARK);
        hMetrics = Mk(w, L"BUTTON", L"Modern metrics (32 px title bar, thin borders)", BS_AUTOCHECKBOX, 14, 254, 330, 20, ID_METRICS);
        Mk(w, L"BUTTON", L"Apply", BS_DEFPUSHBUTTON, 14, 286, 90, 28, ID_APPLY);
        hStatus = Mk(w, L"STATIC", L"", 0, 14, 324, 320, 32, 0);
        Load();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_APPLY) Apply();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cl, int sh)
{
    WNDCLASSW wc;
    MSG msg;
    HWND w;

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = L"W11Settings";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    w = CreateWindowW(L"W11Settings", L"Win11 Shell Settings", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                      CW_USEDEFAULT, CW_USEDEFAULT, 380, 410, NULL, NULL, hi, NULL);
    ShowWindow(w, sh);
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (!IsDialogMessageW(w, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
