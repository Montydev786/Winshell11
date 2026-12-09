/* Win11ShellInstaller.exe - installs Win11Shell components into a Winlator image.
 * Build: x86_64-w64-mingw32-gcc -municode -mwindows -O2 -o Win11ShellInstaller.exe \
 *        Win11ShellInstaller.c -lcomctl32 -lshlwapi
 * Runs inside Winlator (Wine). Z:\ is the Winlator imagefs root.
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdarg.h>
#include <wchar.h>

#define MAXT 64
#define IDC_SCAN     103
#define IDC_TARGETS  104
#define IDC_COMPS    105
#define IDC_MODE_REP 106
#define IDC_MODE_NOP 107
#define IDC_INSTALL  108
#define IDC_RESTORE  109
#define IDC_LOG      110

typedef struct { WCHAR dir[MAX_PATH]; int bits; } Target;
static Target g_t[MAXT];
static int g_nt;
static HWND hWineRoot, hHomeRoot, hTargets, hComps, hLog, hRadRep, hRadNop, hMain;
static WCHAR g_exedir[MAX_PATH], g_payload[MAX_PATH];

static void Log(const WCHAR *fmt, ...)
{
    WCHAR b[1200];
    va_list ap;
    int n;
    va_start(ap, fmt);
    _vsnwprintf(b, 1100, fmt, ap);
    va_end(ap);
    b[1100] = 0;
    wcscat(b, L"\r\n");
    n = GetWindowTextLengthW(hLog);
    SendMessageW(hLog, EM_SETSEL, n, n);
    SendMessageW(hLog, EM_REPLACESEL, FALSE, (LPARAM)b);
}

static BOOL Exists(const WCHAR *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

/* PE machine of a file: 32, 64, or 0 if not a PE */
static int PeBits(const WCHAR *path)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    IMAGE_DOS_HEADER dos;
    DWORD sig, rd;
    WORD mach;
    int r = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (ReadFile(h, &dos, sizeof dos, &rd, NULL) && rd == sizeof dos && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        SetFilePointer(h, dos.e_lfanew, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
        ReadFile(h, &sig, 4, &rd, NULL) && sig == IMAGE_NT_SIGNATURE &&
        ReadFile(h, &mach, 2, &rd, NULL) && rd == 2)
        r = (mach == IMAGE_FILE_MACHINE_AMD64) ? 64 : (mach == IMAGE_FILE_MACHINE_I386) ? 32 : 0;
    CloseHandle(h);
    return r;
}

/* CRC32 + size, used to verify backups and copies */
static DWORD Crc(const WCHAR *path, ULONGLONG *size)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    static BYTE buf[65536];
    DWORD rd, c = 0xFFFFFFFF, i;
    LARGE_INTEGER sz;
    *size = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (GetFileSizeEx(h, &sz)) *size = sz.QuadPart;
    while (ReadFile(h, buf, sizeof buf, &rd, NULL) && rd)
        for (i = 0; i < rd; i++) {
            int k;
            c ^= buf[i];
            for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320 & (0 - (c & 1)));
        }
    CloseHandle(h);
    return ~c;
}

static BOOL SameFile(const WCHAR *a, const WCHAR *b)
{
    ULONGLONG s1, s2;
    DWORD c1 = Crc(a, &s1), c2 = Crc(b, &s2);
    return s1 == s2 && c1 == c2;
}

static void AddTarget(const WCHAR *dir, int bits)
{
    if (g_nt >= MAXT || !Exists(dir)) return;
    wcscpy(g_t[g_nt].dir, dir);
    g_t[g_nt].bits = bits;
    g_nt++;
}

static void Scan(void)
{
    WCHAR root[MAX_PATH], home[MAX_PATH], pat[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    LVITEMW it;
    int i;

    GetWindowTextW(hWineRoot, root, MAX_PATH);
    GetWindowTextW(hHomeRoot, home, MAX_PATH);
    g_nt = 0;
    ListView_DeleteAllItems(hTargets);

    swprintf(p, MAX_PATH, L"%s\\i386-windows", root);   AddTarget(p, 32);
    swprintf(p, MAX_PATH, L"%s\\x86_64-windows", root); AddTarget(p, 64);

    swprintf(pat, MAX_PATH, L"%s\\*", home);
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            swprintf(p, MAX_PATH, L"%s\\%s\\.wine\\drive_c\\windows\\system32", home, fd.cFileName); AddTarget(p, 64);
            swprintf(p, MAX_PATH, L"%s\\%s\\.wine\\drive_c\\windows\\syswow64", home, fd.cFileName); AddTarget(p, 32);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    for (i = 0; i < g_nt; i++) {
        memset(&it, 0, sizeof it);
        it.mask = LVIF_TEXT;
        it.iItem = i;
        it.pszText = g_t[i].dir;
        ListView_InsertItem(hTargets, &it);
        ListView_SetItemText(hTargets, i, 1, g_t[i].bits == 64 ? L"x64" : L"x86");
        ListView_SetItemState(hTargets, i, INDEXTOSTATEIMAGEMASK(2), LVIS_STATEIMAGEMASK);
    }
    Log(L"Found %d target folder(s).", g_nt);
}

static void LoadComponents(void)
{
    static const WCHAR *sub[] = { L"x86_64-windows", L"i386-windows" };
    WCHAR pat[MAX_PATH];
    WIN32_FIND_DATAW fd;
    int s, n = 0;
    LVITEMW it;

    ListView_DeleteAllItems(hComps);
    for (s = 0; s < 2; s++) {
        HANDLE h;
        swprintf(pat, MAX_PATH, L"%s\\%s\\*", g_payload, sub[s]);
        h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            LVFINDINFOW fi;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            memset(&fi, 0, sizeof fi);
            fi.flags = LVFI_STRING;
            fi.psz = fd.cFileName;
            if (ListView_FindItem(hComps, -1, &fi) >= 0) continue;
            memset(&it, 0, sizeof it);
            it.mask = LVIF_TEXT;
            it.iItem = n;
            it.pszText = fd.cFileName;
            ListView_InsertItem(hComps, &it);
            ListView_SetItemState(hComps, n, INDEXTOSTATEIMAGEMASK(2), LVIS_STATEIMAGEMASK);
            n++;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!n) Log(L"No payload files found under %s - put the built binaries there first.", g_payload);
}

static BOOL Checked(HWND lv, int i) { return (ListView_GetItemState(lv, i, LVIS_STATEIMAGEMASK) >> 12) == 2; }

/* returns 0 = done/would do, 1 = skipped, -1 = error */
static int InstallOne(const Target *t, const WCHAR *name, const WCHAR *stamp, BOOL dry)
{
    WCHAR src[MAX_PATH], dst[MAX_PATH], bdir[MAX_PATH], bak[MAX_PATH], tmp[MAX_PATH], man[MAX_PATH];
    FILE *f;

    swprintf(src, MAX_PATH, L"%s\\%s\\%s", g_payload, t->bits == 64 ? L"x86_64-windows" : L"i386-windows", name);
    swprintf(dst, MAX_PATH, L"%s\\%s", t->dir, name);

    if (!Exists(src)) return 1;                                   /* no build for this architecture */
    if (!Exists(dst)) { Log(L"  skip %s: not present in target (new files are never added)", name); return 1; }
    if (PeBits(src) != t->bits) { Log(L"  skip %s: payload architecture mismatch", name); return 1; }
    if (PeBits(dst) && PeBits(dst) != t->bits) { Log(L"  skip %s: target architecture mismatch", name); return 1; }
    if (dry) { Log(L"  would replace %s\\%s", t->dir, name); return 0; }

    swprintf(bdir, MAX_PATH, L"%s\\Win11Backup\\%s", t->dir, stamp);
    SHCreateDirectoryExW(NULL, bdir, NULL);
    swprintf(bak, MAX_PATH, L"%s\\%s", bdir, name);
    if (!CopyFileW(dst, bak, TRUE)) { Log(L"  ERROR: backup of %s failed (%lu), file not replaced", name, GetLastError()); return -1; }
    if (!SameFile(dst, bak)) { Log(L"  ERROR: backup verification failed for %s, file not replaced", name); return -1; }

    swprintf(man, MAX_PATH, L"%s\\manifest.txt", bdir);
    f = _wfopen(man, L"a, ccs=UTF-8");
    if (f) { fwprintf(f, L"%s\n", name); fclose(f); }

    swprintf(tmp, MAX_PATH, L"%s.w11new", dst);
    if (!CopyFileW(src, tmp, FALSE) || !MoveFileExW(tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        Log(L"  ERROR: replacing %s failed (%lu), restoring original", name, GetLastError());
        DeleteFileW(tmp);
        CopyFileW(bak, dst, FALSE);
        return -1;
    }
    if (!SameFile(dst, src)) {
        Log(L"  ERROR: verification failed, rolling back %s", name);
        CopyFileW(bak, dst, FALSE);
        return -1;
    }
    Log(L"  replaced %s", name);
    return 0;
}

/* "Do not replace" mode: only drop Win11Settings.exe into each container's Program Files */
static void CopySettings(const WCHAR *home)
{
    WCHAR pat[MAX_PATH], d[MAX_PATH], pf[MAX_PATH], s[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;

    swprintf(s, MAX_PATH, L"%s\\Win11Settings.exe", g_payload);
    if (!Exists(s)) { Log(L"Win11Settings.exe not found next to the installer; nothing to install."); return; }
    swprintf(pat, MAX_PATH, L"%s\\*", home);
    h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        swprintf(pf, MAX_PATH, L"%s\\%s\\.wine\\drive_c\\Program Files", home, fd.cFileName);
        if (!Exists(pf)) continue;
        swprintf(d, MAX_PATH, L"%s\\Win11Shell", pf);
        SHCreateDirectoryExW(NULL, d, NULL);
        wcscat(d, L"\\Win11Settings.exe");
        if (CopyFileW(s, d, FALSE)) Log(L"  installed %s", d); else Log(L"  FAILED %s (%lu)", d, GetLastError());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void DoInstall(void)
{
    WCHAR stamp[32], home[MAX_PATH];
    SYSTEMTIME st;
    int i, c, ok = 0, skip = 0, err = 0, nc = ListView_GetItemCount(hComps);
    BOOL dry = SendMessageW(hRadNop, BM_GETCHECK, 0, 0) == BST_CHECKED;

    GetLocalTime(&st);
    swprintf(stamp, 32, L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    if (!dry && MessageBoxW(hMain, L"The ticked files will be replaced in the ticked folders.\n"
                            L"Originals are backed up and verified first.\n\nContinue?",
                            L"Win11 Shell Setup", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    if (dry) Log(L"== CHECK ONLY - nothing is replaced =="); else Log(L"== INSTALL %s ==", stamp);
    for (i = 0; i < g_nt; i++) {
        if (!Checked(hTargets, i)) continue;
        Log(L"%s", g_t[i].dir);
        for (c = 0; c < nc; c++) {
            WCHAR name[MAX_PATH];
            int r;
            if (!Checked(hComps, c)) continue;
            ListView_GetItemText(hComps, c, 0, name, MAX_PATH);
            r = InstallOne(&g_t[i], name, stamp, dry);
            if (r == 0) ok++; else if (r > 0) skip++; else err++;
        }
    }
    if (dry) {
        GetWindowTextW(hHomeRoot, home, MAX_PATH);
        Log(L"Installing Win11Settings.exe side by side (no system file is touched):");
        CopySettings(home);
    }
    Log(L"Done: %d %s, %d skipped, %d errors.", ok, dry ? L"would change" : L"replaced", skip, err);
    if (!dry && ok) Log(L"Restart the container to load the new shell.");
}

static void DoRestore(void)
{
    int i, n = 0;
    WCHAR pat[MAX_PATH], newest[MAX_PATH], bdir[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;

    if (MessageBoxW(hMain, L"Restore the most recent backup in every ticked folder?\n"
                    L"The current files will be overwritten.", L"Win11 Shell Setup",
                    MB_YESNO | MB_ICONWARNING) != IDYES) return;
    for (i = 0; i < g_nt; i++) {
        if (!Checked(hTargets, i)) continue;
        swprintf(pat, MAX_PATH, L"%s\\Win11Backup\\*", g_t[i].dir);
        newest[0] = 0;
        h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.' &&
                wcscmp(fd.cFileName, newest) > 0) wcscpy(newest, fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        if (!newest[0]) continue;

        swprintf(bdir, MAX_PATH, L"%s\\Win11Backup\\%s", g_t[i].dir, newest);
        swprintf(pat, MAX_PATH, L"%s\\*", bdir);
        h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            WCHAR s[MAX_PATH], d[MAX_PATH];
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !wcscmp(fd.cFileName, L"manifest.txt")) continue;
            swprintf(s, MAX_PATH, L"%s\\%s", bdir, fd.cFileName);
            swprintf(d, MAX_PATH, L"%s\\%s", g_t[i].dir, fd.cFileName);
            if (CopyFileW(s, d, FALSE)) { Log(L"restored %s", d); n++; }
            else Log(L"FAILED to restore %s (%lu)", d, GetLastError());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    Log(L"Restore finished: %d file(s).", n);
}

static HWND Mk(HWND p, const WCHAR *cls, const WCHAR *txt, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h, p, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return c;
}

static LRESULT CALLBACK WndProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: {
        LVCOLUMNW col;
        DWORD ex = LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT;
        hMain = w;
        Mk(w, L"STATIC", L"Wine lib folder (contains i386-windows and x86_64-windows):", 0, 10, 8, 600, 16, 0);
        hWineRoot = Mk(w, L"EDIT", L"Z:\\opt\\wine\\lib\\wine", WS_BORDER | ES_AUTOHSCROLL, 10, 26, 610, 22, 101);
        Mk(w, L"STATIC", L"Containers folder (every container inside is scanned):", 0, 10, 54, 600, 16, 0);
        hHomeRoot = Mk(w, L"EDIT", L"Z:\\home", WS_BORDER | ES_AUTOHSCROLL, 10, 72, 520, 22, 102);
        Mk(w, L"BUTTON", L"Scan", BS_PUSHBUTTON, 540, 72, 80, 22, IDC_SCAN);
        Mk(w, L"STATIC", L"Target folders (untick = do not replace there):", 0, 10, 100, 600, 16, 0);
        hTargets = Mk(w, WC_LISTVIEWW, L"", WS_BORDER | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 10, 118, 610, 130, IDC_TARGETS);
        ListView_SetExtendedListViewStyle(hTargets, ex);
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = L"Folder"; col.cx = 520; ListView_InsertColumn(hTargets, 0, &col);
        col.pszText = L"Arch";   col.cx = 70;  ListView_InsertColumn(hTargets, 1, &col);
        Mk(w, L"STATIC", L"Components (untick = do not replace this file):", 0, 10, 254, 600, 16, 0);
        hComps = Mk(w, WC_LISTVIEWW, L"", WS_BORDER | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL, 10, 272, 610, 90, IDC_COMPS);
        ListView_SetExtendedListViewStyle(hComps, ex);
        col.pszText = L"File"; col.cx = 580; ListView_InsertColumn(hComps, 0, &col);
        hRadRep = Mk(w, L"BUTTON", L"Replace files (automatic verified backup first)", BS_AUTORADIOBUTTON | WS_GROUP, 10, 370, 400, 20, IDC_MODE_REP);
        hRadNop = Mk(w, L"BUTTON", L"Do NOT replace anything (check only + install Settings app)", BS_AUTORADIOBUTTON, 10, 392, 420, 20, IDC_MODE_NOP);
        SendMessageW(hRadRep, BM_SETCHECK, BST_CHECKED, 0);
        Mk(w, L"BUTTON", L"Install", BS_DEFPUSHBUTTON, 440, 384, 85, 28, IDC_INSTALL);
        Mk(w, L"BUTTON", L"Restore", BS_PUSHBUTTON, 535, 384, 85, 28, IDC_RESTORE);
        hLog = Mk(w, L"EDIT", L"", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 10, 420, 610, 130, IDC_LOG);
        LoadComponents();
        Scan();
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_SCAN:    Scan(); break;
        case IDC_INSTALL: DoInstall(); break;
        case IDC_RESTORE: DoRestore(); break;
        }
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
    WCHAR *sl;
    INITCOMMONCONTROLSEX ic = { sizeof ic, ICC_LISTVIEW_CLASSES };

    InitCommonControlsEx(&ic);
    GetModuleFileNameW(NULL, g_exedir, MAX_PATH);
    sl = wcsrchr(g_exedir, L'\\');
    if (sl) *sl = 0;
    swprintf(g_payload, MAX_PATH, L"%s\\payload", g_exedir);
    if (!Exists(g_payload)) wcscpy(g_payload, g_exedir);    /* flat layout fallback */

    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = L"W11Setup";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    w = CreateWindowW(L"W11Setup", L"Win11 Shell Setup for Winlator", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                      CW_USEDEFAULT, CW_USEDEFAULT, 646, 596, NULL, NULL, hi, NULL);
    ShowWindow(w, sh);
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (!IsDialogMessageW(w, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
