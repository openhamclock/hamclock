/* HamClock.exe: starts the HamClock engine without a console, shows it in its own window and sits in the
 * notification area so it can be opened again, changed or quit.
 *
 * the engine is the ordinary web-only HamClock, engine\usr\bin\hamclock-web-<size>.exe, run as a copy named
 * hamclock-web.exe so Windows Firewall asks about it just once, not for each size. its window is
 * live.html shown by Edge or Chrome as an app, ie, without tabs or an address bar, else in the usual browser.
 *
 *   HamClock.exe              start, or show the window if already running
 *   HamClock.exe --settings   same but open Settings
 *   HamClock.exe --quit       stop the one that is running, if any, and wait for it (used by the installer)
 *   HamClock.exe --uninstall  same, and no longer start at sign-in (used by the installer)
 */

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <appmodel.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "resource.h"

#ifndef KF_FLAG_RETURN_FILTER_REDIRECTION_TARGET
#define KF_FLAG_RETURN_FILTER_REDIRECTION_TARGET 0x00040000     // Windows 10 1703, not in older MinGW headers
#endif

#define APP         L"HamClock"
#define WCLASS      L"HamClockTray"
#define MUTEX       L"HamClock.OneCopy"
#define RUN_KEY     L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define WM_TRAY     (WM_APP+1)          // from our notification area icon
#define WM_COMMAND2 (WM_APP+2)          // do IDM_x in wParam
#define DEF_BACKEND L"ohb.hamclock.app:80"
#define DEF_SIZE    L"1600x960"
#define START_TO    60000               // give up if engine is not ready after this long, ms
#define VIEW_MIN    3000                // window that ends sooner than this was not closed by the user, ms

static const struct { const wchar_t *size, *label; } sizes[] = {
    {L"800x480",   L"800 x 480"},
    {L"1600x960",  L"1600 x 960 (recommended)"},
    {L"2400x1440", L"2400 x 1440"},
    {L"3200x1920", L"3200 x 1920"},
};
#define N_SIZES ((int)(sizeof(sizes)/sizeof(sizes[0])))
static const wchar_t *backends[] = { DEF_BACKEND, L"hamclock.com:80" };

// how another copy of us asks the one already running to do something
enum { ASK_OPEN, ASK_SETTINGS, ASK_QUIT, N_ASK };
static const wchar_t *ask_names[N_ASK] = { L"HamClock.Open", L"HamClock.Settings", L"HamClock.Quit" };
static HANDLE asks[N_ASK];

static HINSTANCE inst;
static HWND main_w, start_w, settings_w;
static UINT taskbar_msg;                // Explorer sends this when it restarts
static wchar_t prog_dir[MAX_PATH], data_dir[MAX_PATH], ini[MAX_PATH];
static BOOL packaged;                   // installed from the Microsoft Store package: its folder is read-only
static wchar_t cfg_size[32], cfg_backend[128];
static BOOL cfg_keep;
static HANDLE job;                      // holds the engine and anything it starts, NULL when not running
static HANDLE engine;                   // the engine itself but only if it could not be put in job
static ULONGLONG engine_t0;             // when started
static BOOL engine_ready;               // whether its web page has answered
static BOOL rest_ready;                 // whether its RESTful port has answered, which is once its Setup is done
static int rest_port, live_port, ro_port;
static HANDLE view;                     // process showing our window, NULL if none or not known
static DWORD view_pid;
static ULONGLONG view_t0;
static BOOL told_keep;
static BOOL want_view;                  // open the window as soon as we can
static BOOL view_closed;                // user closed the window while Settings was open

static int say (UINT flags, const wchar_t *fmt, ...)
{
    wchar_t m[1024];
    va_list ap;
    va_start (ap, fmt);
    vswprintf (m, 1024, fmt, ap);
    va_end (ap);
    return (MessageBoxW (settings_w ? settings_w : NULL, m, APP, flags|MB_SETFOREGROUND));
}

/***** settings *****/

static void loadSettings (void)
{
    GetPrivateProfileStringW (APP, L"Size", DEF_SIZE, cfg_size, 32, ini);
    GetPrivateProfileStringW (APP, L"Backend", DEF_BACKEND, cfg_backend, 128, ini);
    cfg_keep = GetPrivateProfileIntW (APP, L"KeepRunning", 0, ini) != 0;
    int i;
    for (i = 0; i < N_SIZES && wcscmp (cfg_size, sizes[i].size); i++)
        continue;
    if (i == N_SIZES)
        wcscpy (cfg_size, DEF_SIZE);
}

static void saveSettings (void)
{
    WritePrivateProfileStringW (APP, L"Size", cfg_size, ini);
    WritePrivateProfileStringW (APP, L"Backend", cfg_backend, ini);
    WritePrivateProfileStringW (APP, L"KeepRunning", cfg_keep ? L"1" : L"0", ini);
}

static BOOL getAutostart (void)
{
    wchar_t v[MAX_PATH+20];
    DWORD n = sizeof(v);
    return (RegGetValueW (HKEY_CURRENT_USER, RUN_KEY, APP, RRF_RT_REG_SZ, NULL, v, &n) == ERROR_SUCCESS);
}

static void setAutostart (BOOL on)
{
    if (on) {
        wchar_t v[MAX_PATH+20];
        swprintf (v, MAX_PATH+20, L"\"%ls\\HamClock.exe\"", prog_dir);
        RegSetKeyValueW (HKEY_CURRENT_USER, RUN_KEY, APP, REG_SZ, v, (DWORD)((wcslen(v)+1)*sizeof(wchar_t)));
    } else
        RegDeleteKeyValueW (HKEY_CURRENT_USER, RUN_KEY, APP);
}

/* tidy up a server the user typed: allow a pasted http://, add :80 if no port. return whether it can be used
 */
static BOOL fixBackend (wchar_t *s, int max)
{
    StrTrimW (s, L" \t\r\n/");
    if (!_wcsnicmp (s, L"http://", 7))
        memmove (s, s+7, (wcslen(s+7)+1)*sizeof(wchar_t));
    wchar_t *colon = wcschr (s, L':');
    if (!colon) {
        if ((int)wcslen(s) + 4 > max)
            return (FALSE);
        colon = s + wcslen(s);
        wcscat (s, L":80");
    }
    if (colon == s)
        return (FALSE);
    for (wchar_t *p = s; p < colon; p++)
        if (!((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z') || (*p >= L'0' && *p <= L'9')
                                        || *p == L'.' || *p == L'-' || *p == L'_'))
            return (FALSE);
    wchar_t *end;
    long port = wcstol (colon+1, &end, 10);
    return (colon[1] >= L'0' && colon[1] <= L'9' && *end == L'\0' && port >= 1 && port <= 65535);
}

/***** network *****/

/* return whether nothing else is using the given port
 */
static BOOL portFree (int port)
{
    SOCKET s = socket (AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET)
        return (FALSE);
    BOOL on = TRUE;
    setsockopt (s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&on, sizeof(on));
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons ((u_short)port);
    a.sin_addr.s_addr = htonl (INADDR_ANY);
    BOOL ok = bind (s, (struct sockaddr *)&a, sizeof(a)) == 0;
    closesocket (s);
    return (ok);
}

/* connect to a port on this PC without waiting long. return socket or INVALID_SOCKET
 */
static SOCKET dial (int port, int ms)
{
    SOCKET s = socket (AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET)
        return (s);
    u_long nb = 1;
    ioctlsocket (s, FIONBIO, &nb);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons ((u_short)port);
    a.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    if (connect (s, (struct sockaddr *)&a, sizeof(a)) != 0) {
        fd_set w, e;
        FD_ZERO (&w); FD_SET (s, &w);
        FD_ZERO (&e); FD_SET (s, &e);
        struct timeval tv = { ms/1000, (ms%1000)*1000 };
        if (WSAGetLastError() != WSAEWOULDBLOCK || select (0, NULL, &w, &e, &tv) <= 0 || !FD_ISSET (s, &w)) {
            closesocket (s);
            return (INVALID_SOCKET);
        }
    }
    nb = 0;
    ioctlsocket (s, FIONBIO, &nb);
    DWORD to = 1000;
    setsockopt (s, SOL_SOCKET, SO_RCVTIMEO, (char*)&to, sizeof(to));
    setsockopt (s, SOL_SOCKET, SO_SNDTIMEO, (char*)&to, sizeof(to));
    return (s);
}

/* return whether a web page of the engine answers. put start of the reply in buf unless NULL
 */
static BOOL ask (int port, const char *page, int ms)
{
    SOCKET s = dial (port, ms);
    if (s == INVALID_SOCKET)
        return (FALSE);
    char req[200], buf[64];
    int n = snprintf (req, sizeof(req), "GET /%s HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n", page);
    BOOL ok = send (s, req, n, 0) == n;
    int got = 0, r;
    while (ok && (r = recv (s, buf, sizeof(buf), 0)) > 0)
        got += r;                                       // all of it, so HamClock doesn't log a broken pipe
    ok = ok && got > 8;
    closesocket (s);
    return (ok);
}

/* find the address other devices can use to reach this PC, "" if none
 */
static void lanAddress (wchar_t *out, int max)
{
    out[0] = L'\0';
    SOCKET s = socket (AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET)
        return;
    struct sockaddr_in a = {0};             // nothing is sent, this just asks which way out would be used
    a.sin_family = AF_INET;
    a.sin_port = htons (9);
    a.sin_addr.s_addr = htonl (0x08080808);
    int len = sizeof(a);
    if (connect (s, (struct sockaddr *)&a, sizeof(a)) == 0 && getsockname (s, (struct sockaddr *)&a, &len) == 0
                                        && a.sin_addr.s_addr != htonl (INADDR_LOOPBACK)) {
        u_long ip = ntohl (a.sin_addr.s_addr);
        swprintf (out, max, L"%lu.%lu.%lu.%lu", ip>>24, (ip>>16)&255, (ip>>8)&255, ip&255);
    }
    closesocket (s);
}

/***** engine *****/

/* return whether the engine, or a copy it restarted itself as, is still running
 */
static BOOL engineAlive (void)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info;
    if (engine)
        return (WaitForSingleObject (engine, 0) == WAIT_TIMEOUT);
    return (job && QueryInformationJobObject (job, JobObjectBasicAccountingInformation, &info, sizeof(info), NULL)
                && info.ActiveProcesses > 0);
}

/* C:\Users\me -> /c/Users/me
 */
static void unixPath (const wchar_t *win, wchar_t *out, int max)
{
    if (win[0] && win[1] == L':')
        swprintf (out, max, L"/%lc%ls", towlower(win[0]), win+2);
    else
        swprintf (out, max, L"%ls", win);
    for (; *out; out++)
        if (*out == L'\\')
            *out = L'/';
}

static BOOL startEngine (void)
{
    // use the usual ports unless something else on this PC already does.
    // allow a moment in case it is just us still letting go of them after a restart
    int base;
    for (int i = 0; i < 6 && !(portFree (8080) && portFree (8081) && portFree (8082)); i++)
        Sleep (250);
    for (base = 8080; base < 9080; base += 10)
        if (portFree (base) && portFree (base+1) && portFree (base+2))
            break;
    rest_port = base;
    live_port = base+1;
    ro_port = base+2;

    wchar_t exe[MAX_PATH], sized[MAX_PATH], data[MAX_PATH], udata[MAX_PATH], log[MAX_PATH], cmd[2048], path[2048];
    swprintf (sized, MAX_PATH, L"%ls\\engine\\usr\\bin\\hamclock-web-%ls.exe", prog_dir, cfg_size);
    swprintf (exe, MAX_PATH, L"%ls\\engine\\usr\\bin\\hamclock-web.exe", prog_dir);
    // shortcut: a package's folder is read-only, so there it runs each size as it is and Windows Firewall asks
    // about each one. Declare desktop2:FirewallRules in AppxManifest.xml if people find that a bother
    BOOL copied = !packaged && CopyFileW (sized, exe, FALSE);
    for (int i = 0; i < 10 && !copied && !packaged; i++) {      // the last one might still be letting go of it
        Sleep (200);
        copied = CopyFileW (sized, exe, FALSE);
    }
    if (!copied)
        wcscpy (exe, sized);
    swprintf (data, MAX_PATH, L"%ls\\data", data_dir);
    CreateDirectoryW (data, NULL);
    unixPath (data, udata, MAX_PATH);
    swprintf (cmd, 2048, L"\"%ls\" -b %ls -d \"%ls\" -e %d -w %d -r %d", exe, cfg_backend, udata,
                                        rest_port, live_port, ro_port);

    // it needs its own sh first, then curl.exe which comes with Windows
    wchar_t sys[MAX_PATH], win[MAX_PATH];
    GetSystemDirectoryW (sys, MAX_PATH);
    GetWindowsDirectoryW (win, MAX_PATH);
    swprintf (path, 2048, L"%ls\\engine\\usr\\bin;%ls;%ls", prog_dir, sys, win);
    SetEnvironmentVariableW (L"PATH", path);
    SetEnvironmentVariableW (L"HOME", data_dir);
    SetEnvironmentVariableW (L"LANG", L"C.UTF-8");
    SetEnvironmentVariableW (L"LC_ALL", NULL);
    SetEnvironmentVariableW (L"MSYSTEM", NULL);
    SetEnvironmentVariableW (L"MSYS", NULL);
    SetEnvironmentVariableW (L"CYGWIN", NULL);

    // anything it prints before it opens its own log
    swprintf (log, MAX_PATH, L"%ls\\start-log.txt", data_dir);
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    HANDLE out = CreateFileW (log, GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE, &sa,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    HANDLE in = CreateFileW (L"NUL", GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si;
    ZeroMemory (&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = si.hStdError = out;

    // the job makes sure nothing is left running after we are gone, no matter how
    job = CreateJobObjectW (NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = {0};
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject (job, JobObjectExtendedLimitInformation, &lim, sizeof(lim));

    PROCESS_INFORMATION pi = {0};
    BOOL ok = CreateProcessW (exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW|CREATE_SUSPENDED, NULL, data_dir, &si, &pi);
    DWORD err = GetLastError();
    if (ok) {
        BOOL in_job = AssignProcessToJobObject (job, pi.hProcess);
        ResumeThread (pi.hThread);
        CloseHandle (pi.hThread);
        if (in_job)
            CloseHandle (pi.hProcess);
        else
            engine = pi.hProcess;
    }
    CloseHandle (out);
    CloseHandle (in);
    engine_ready = rest_ready = FALSE;
    want_view = TRUE;
    engine_t0 = GetTickCount64();
    if (!ok) {
        CloseHandle (job);
        job = NULL;
        say (MB_ICONERROR, L"HamClock's engine could not be started (error %lu):\n\n%ls\n\n"
                           L"If a virus scanner removed that file, allow it there and install HamClock again.", err, exe);
    }
    return (ok);
}

static void stopEngine (BOOL nicely)
{
    if (!job)
        return;
    if (nicely && engineAlive() && ask (rest_port, "exit", 500))
        for (int i = 0; i < 30 && engineAlive(); i++)
            Sleep (100);
    TerminateJobObject (job, 0);
    CloseHandle (job);
    job = NULL;
    if (engine) {
        TerminateProcess (engine, 0);
        CloseHandle (engine);
        engine = NULL;
    }
    engine_ready = rest_ready = FALSE;
}

/***** window *****/

static void viewProfile (wchar_t *prof)
{
    swprintf (prof, MAX_PATH, L"%ls\\window", data_dir);
}

/* Edge can hand our window to another copy of itself and end the one we started, so if that is gone look for
 * whichever one now has our profile. Edge and Chrome name a hidden window after it.
 */
static BOOL viewAlive (void)
{
    if (view && WaitForSingleObject (view, 0) == WAIT_TIMEOUT)
        return (TRUE);

    wchar_t prof[MAX_PATH];
    viewProfile (prof);
    DWORD pid = 0;
    HWND w = FindWindowExW (HWND_MESSAGE, NULL, L"Chrome_MessageWindow", prof);
    if (w)
        GetWindowThreadProcessId (w, &pid);
    HANDLE p = pid ? OpenProcess (SYNCHRONIZE|PROCESS_TERMINATE, FALSE, pid) : NULL;
    if (!p)
        return (FALSE);
    if (view)
        CloseHandle (view);
    view = p;
    view_pid = pid;
    return (TRUE);
}

/* Edge and Chrome only give a window its page's 16x16 icon, stretched, which looks blurry on the taskbar. So give
 * HamClock's window ours, unless it still has it: they set theirs again whenever the page loads.
 */
static void setViewIcon (HWND w)
{
    static const int types[2] = { ICON_BIG, ICON_SMALL }, metrics[2] = { SM_CXICON, SM_CXSMICON };
    static HICON icons[2];

    // but not a window that HamClock opened for some other web site
    wchar_t title[50];
    if (GetWindowTextW (w, title, 50) == 0 || wcsncmp (title, APP, wcslen(APP)) != 0)
        return;

    for (int i = 0; i < 2; i++) {
        DWORD_PTR has;
        if (!icons[i])
            icons[i] = (HICON) LoadImageW (inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics (metrics[i]),
                                        GetSystemMetrics (metrics[i]), 0);
        if (icons[i] && SendMessageTimeoutW (w, WM_GETICON, types[i], 0, SMTO_ABORTIFHUNG, 200, &has)
                                        && (HICON) has != icons[i])
            SendMessageTimeoutW (w, WM_SETICON, types[i], (LPARAM) icons[i], SMTO_ABORTIFHUNG, 200, &has);
    }
}

/* call with each visible top level window that belongs to our view: lParam 0 to bring to front, 1 to close,
 * 2 to give it our icon
 */
static BOOL CALLBACK eachView (HWND w, LPARAM what)
{
    DWORD pid = 0;
    GetWindowThreadProcessId (w, &pid);
    if (pid != view_pid || !IsWindowVisible (w) || GetWindow (w, GW_OWNER) || GetWindowTextLengthW (w) == 0)
        return (TRUE);
    if (what == 2)
        setViewIcon (w);
    else if (what == 1)
        PostMessageW (w, WM_CLOSE, 0, 0);
    else {
        if (IsIconic (w))
            ShowWindow (w, SW_RESTORE);
        SetForegroundWindow (w);
    }
    return (TRUE);
}

static void closeView (void)
{
    if (viewAlive()) {
        EnumWindows (eachView, 1);
        if (WaitForSingleObject (view, 4000) == WAIT_TIMEOUT)
            TerminateProcess (view, 0);
    }
    if (view)
        CloseHandle (view);
    view = NULL;
}

/* find a program from its registered App Path. return whether found
 */
static BOOL appPath (const wchar_t *exe, wchar_t *out, int max)
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE, HKEY_LOCAL_MACHINE };
    static const DWORD wow[] = { 0, RRF_SUBKEY_WOW6464KEY, RRF_SUBKEY_WOW6432KEY };
    wchar_t key[200];
    swprintf (key, 200, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\%ls", exe);
    for (int i = 0; i < 3; i++) {
        DWORD n = max*sizeof(wchar_t);
        if (RegGetValueW (roots[i], key, NULL, RRF_RT_REG_SZ|wow[i], NULL, out, &n) == ERROR_SUCCESS) {
            PathUnquoteSpacesW (out);
            if (PathFileExistsW (out))
                return (TRUE);
        }
    }
    return (FALSE);
}

static BOOL findBrowser (wchar_t *out, int max)
{
    if (appPath (L"msedge.exe", out, max))
        return (TRUE);
    static const wchar_t *const usual[] = {
        L"%ProgramFiles(x86)%\\Microsoft\\Edge\\Application\\msedge.exe",
        L"%ProgramFiles%\\Microsoft\\Edge\\Application\\msedge.exe",
    };
    for (int i = 0; i < 2; i++)
        if (ExpandEnvironmentStringsW (usual[i], out, max) && PathFileExistsW (out))
            return (TRUE);
    return (appPath (L"chrome.exe", out, max));
}

static void openView (void)
{
    // already open?
    if (viewAlive()) {
        EnumWindows (eachView, 0);
        return;
    }
    if (view)
        CloseHandle (view);
    view = NULL;

    wchar_t url[100], browser[MAX_PATH];
    swprintf (url, 100, L"http://127.0.0.1:%d/live.html", live_port);
    if (findBrowser (browser, MAX_PATH)) {

        // give it a profile of its own so it is separate from normal browsing and we can tell when it closes.
        // the first time also set a size, after that it remembers where the user left it.
        wchar_t prof[MAX_PATH], sz[100] = L"", cmd[2048];
        viewProfile (prof);
        if (!PathFileExistsW (prof)) {
            RECT wa;
            SystemParametersInfoW (SPI_GETWORKAREA, 0, &wa, 0);
            HDC dc = GetDC (NULL);
            double scale = GetDeviceCaps (dc, LOGPIXELSX)/96.0;
            ReleaseDC (NULL, dc);
            int ww = (int)((wa.right-wa.left)/scale), wh = (int)((wa.bottom-wa.top)/scale);
            int w = _wtoi(cfg_size), h;
            if (w > ww*9/10) w = ww*9/10;
            h = w*3/5 + 40;                             // room for title bar
            if (h > wh*95/100) { h = wh*95/100; w = (h-40)*5/3; }
            swprintf (sz, 100, L" --window-size=%d,%d --window-position=%d,%d", w, h, (ww-w)/2, (wh-h)/2);
        }
        swprintf (cmd, 2048, L"\"%ls\" --app=%ls --user-data-dir=\"%ls\" --no-first-run --no-default-browser-check"
                    L" --disable-background-mode --disable-sync --disable-features=Translate%ls", browser, url, prof, sz);
        STARTUPINFOW si;
        ZeroMemory (&si, sizeof(si));
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi = {0};
        if (CreateProcessW (browser, cmd, NULL, NULL, FALSE, 0, NULL, data_dir, &si, &pi)) {
            CloseHandle (pi.hThread);
            view = pi.hProcess;
            view_pid = pi.dwProcessId;
            view_t0 = GetTickCount64();
            AllowSetForegroundWindow (view_pid);
            return;
        }
    }

    // no luck so use whatever browser the user likes
    ShellExecuteW (NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}

/***** notification area *****/

static void tray (DWORD what, const wchar_t *info)
{
    NOTIFYICONDATAW n = {0};
    n.cbSize = sizeof(n);
    n.hWnd = main_w;
    n.uID = 1;
    n.uFlags = NIF_ICON|NIF_MESSAGE|NIF_TIP;
    n.uCallbackMessage = WM_TRAY;
    n.hIcon = (HICON) LoadImageW (inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                        GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    wcscpy (n.szTip, APP);
    if (info) {
        n.uFlags |= NIF_INFO;
        wcscpy (n.szInfoTitle, APP);
        lstrcpynW (n.szInfo, info, 256);
        n.dwInfoFlags = NIIF_INFO;
    }
    Shell_NotifyIconW (what, &n);
}

static void trayMenu (void)
{
    HMENU m = CreatePopupMenu();
    AppendMenuW (m, MF_STRING, IDM_OPEN, L"&Open HamClock");
    AppendMenuW (m, MF_STRING, IDM_SETTINGS, L"&Settings...");
    AppendMenuW (m, MF_SEPARATOR, 0, NULL);
    UINT up = MF_STRING | (rest_ready ? 0 : MF_GRAYED);    // HamClock's own pages, on its RESTful port
    AppendMenuW (m, up, IDM_ADIF, L"Upload &ADIF Log...");
    AppendMenuW (m, up, IDM_PARKS, L"Upload &POTA Hunted Parks...");
    AppendMenuW (m, up, IDM_ANTENNAS, L"VOACAP A&ntenna Settings...");
    AppendMenuW (m, MF_SEPARATOR, 0, NULL);
    AppendMenuW (m, MF_STRING, IDM_VIEWLOG, L"&View Log");
    AppendMenuW (m, MF_STRING, IDM_LOGFOLDER, L"Open &Log Folder");
    AppendMenuW (m, MF_SEPARATOR, 0, NULL);
    AppendMenuW (m, MF_STRING, IDM_QUIT, L"&Quit HamClock");
    SetMenuDefaultItem (m, IDM_OPEN, FALSE);
    POINT p;
    GetCursorPos (&p);
    SetForegroundWindow (main_w);
    TrackPopupMenu (m, TPM_RIGHTBUTTON, p.x, p.y, 0, main_w, NULL);
    PostMessageW (main_w, WM_NULL, 0, 0);
    DestroyMenu (m);
}

static INT_PTR CALLBACK startingProc (HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)w; (void)wp; (void)lp;
    return (msg == WM_INITDIALOG);
}

static void showStarting (BOOL on)
{
    if (on && !start_w)
        start_w = CreateDialogParamW (inst, MAKEINTRESOURCEW(IDD_STARTING), NULL, startingProc, 0);
    else if (!on && start_w) {
        DestroyWindow (start_w);
        start_w = NULL;
    }
}

static void quit (void)
{
    tray (NIM_DELETE, NULL);
    showStarting (FALSE);
    closeView();
    stopEngine (TRUE);
    DestroyWindow (main_w);
}

/***** settings window *****/

/***** the log in Settings *****/

#define LOG_SHOW    65536               // how much of the end of the log Settings shows at first, and reads at once
#define LOG_MAX     524288              // most characters Settings keeps, dropping the oldest

static LONGLONG log_off;                // how much of diagnostic-log.txt Settings has shown

/* add len bytes of UTF-8 lines to the end of the log box, then show the end, or, if hold, leave the view and any
 * selection where they are
 */
static void appendLog (HWND e, const char *s, int len, BOOL hold)
{
    int wn = MultiByteToWideChar (CP_UTF8, 0, s, len, NULL, 0);
    wchar_t *t = (wchar_t *) malloc (wn*sizeof(wchar_t)), *out = (wchar_t *) malloc ((2*wn+1)*sizeof(wchar_t));
    if (!t || !out || wn <= 0) {
        free (t);
        free (out);
        return;
    }
    MultiByteToWideChar (CP_UTF8, 0, s, len, t, wn);
    int k = 0;
    for (int i = 0; i < wn; i++) {
        if (t[i] == L'\n' && (i == 0 || t[i-1] != L'\r'))
            out[k++] = L'\r';                           // what an edit box needs
        out[k++] = t[i];
    }
    out[k] = 0;

    DWORD ss = 0, se = 0;
    SendMessageW (e, EM_GETSEL, (WPARAM) &ss, (LPARAM) &se);
    LRESULT top = SendMessageW (e, EM_GETFIRSTVISIBLELINE, 0, 0);

    SendMessageW (e, WM_SETREDRAW, FALSE, 0);
    int n = GetWindowTextLengthW (e);
    if (n > LOG_MAX) {
        LRESULT line = SendMessageW (e, EM_LINEFROMCHAR, n/2, 0);
        LRESULT cut = SendMessageW (e, EM_LINEINDEX, line+1, 0);
        if (cut > 0) {
            SendMessageW (e, EM_SETSEL, 0, cut);
            SendMessageW (e, EM_REPLACESEL, FALSE, (LPARAM) L"");
            ss = ss > (DWORD)cut ? ss - (DWORD)cut : 0;
            se = se > (DWORD)cut ? se - (DWORD)cut : 0;
            top = top > line+1 ? top - (line+1) : 0;
            n = GetWindowTextLengthW (e);
        }
    }
    SendMessageW (e, EM_SETSEL, n, n);
    SendMessageW (e, EM_REPLACESEL, FALSE, (LPARAM) out);
    SendMessageW (e, WM_SETREDRAW, TRUE, 0);            // before scrolling, which may do nothing while off
    if (hold) {
        SendMessageW (e, EM_SETSEL, ss, se);
        SendMessageW (e, EM_LINESCROLL, 0, top - SendMessageW (e, EM_GETFIRSTVISIBLELINE, 0, 0));
    } else
        SendMessageW (e, WM_VSCROLL, SB_BOTTOM, 0);     // EM_SCROLLCARET does nothing until the window shows
    InvalidateRect (e, NULL, TRUE);
    free (t);
    free (out);
}

/* show what HamClock has added to its log since last time, or, at first, the end of it.
 * shortcut: a new log is known by being shorter than what was shown, so one that grows past that within half a
 * second of HamClock starting again is missed; compare file IDs if that turns out to matter
 */
static void followLog (HWND w, BOOL first)
{
    wchar_t path[MAX_PATH];
    swprintf (path, MAX_PATH, L"%ls\\data\\diagnostic-log.txt", data_dir);
    HANDLE h = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE, NULL,
                                        OPEN_EXISTING, 0, NULL);  // let HamClock go on writing and renaming it
    if (h == INVALID_HANDLE_VALUE)
        return;
    HWND e = GetDlgItem (w, IDC_LOG);
    LARGE_INTEGER size, at;
    GetFileSizeEx (h, &size);
    if (first)
        log_off = size.QuadPart > LOG_SHOW ? size.QuadPart - LOG_SHOW : 0;
    else if (size.QuadPart < log_off) {
        log_off = 0;                                    // HamClock started again with a new log
        SetWindowTextW (e, L"");
    }
    static char buf[LOG_SHOW];
    DWORD got = 0;
    at.QuadPart = log_off;
    if (size.QuadPart > log_off && SetFilePointerEx (h, at, NULL, FILE_BEGIN)
                                        && ReadFile (h, buf, sizeof(buf), &got, NULL) && got > 0) {
        DWORD n = got, start = 0;
        while (n > 0 && buf[n-1] != '\n')
            n--;                                        // the rest of the last line is still to come
        if (n == 0 && got == sizeof(buf))
            n = got;                                    // a very long line: show it in pieces
        if (first && log_off > 0)
            while (start < n && buf[start++] != '\n')
                ;                                       // begin with a whole line
        log_off += n;
        if (n > start)
            appendLog (e, buf+start, (int)(n-start), IsDlgButtonChecked (w, IDC_HOLD) == BST_CHECKED);
    }
    CloseHandle (h);
}

static INT_PTR CALLBACK settingsProc (HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    switch (msg) {

    case WM_INITDIALOG:
        settings_w = w;
        SendMessageW (w, WM_SETICON, ICON_BIG, (LPARAM) LoadIconW (inst, MAKEINTRESOURCEW(IDI_APP)));
        for (int i = 0; i < N_SIZES; i++) {
            SendDlgItemMessageW (w, IDC_SCRSIZE, CB_ADDSTRING, 0, (LPARAM) sizes[i].label);
            if (!wcscmp (cfg_size, sizes[i].size))
                SendDlgItemMessageW (w, IDC_SCRSIZE, CB_SETCURSEL, i, 0);
        }
        for (int i = 0; i < (int)(sizeof(backends)/sizeof(backends[0])); i++)
            SendDlgItemMessageW (w, IDC_BACKEND, CB_ADDSTRING, 0, (LPARAM) backends[i]);
        SetDlgItemTextW (w, IDC_BACKEND, cfg_backend);
        if (packaged) {                                 // a package can't use the Run key: AppxManifest.xml's StartupTask
            SetDlgItemTextW (w, IDC_AUTOSTART, L"Start at sign-in: in Windows Settings > Apps > Startup");
            EnableWindow (GetDlgItem (w, IDC_AUTOSTART), FALSE);
        } else
            CheckDlgButton (w, IDC_AUTOSTART, getAutostart());
        CheckDlgButton (w, IDC_KEEP, cfg_keep);
        {
            wchar_t ip[40], t[400];
            lanAddress (ip, 40);
            if (ip[0] && job) {
                swprintf (t, 400, L"While HamClock is running, a phone, tablet or other computer on your network can show it at\n"
                                  L"http://%ls:%d/live.html", ip, live_port);
                SetDlgItemTextW (w, IDC_LAN, t);
            }
        }
        {
            // the log in a fixed width font the same size as the rest
            static HFONT log_font;
            LOGFONTW lf;
            HFONT df = (HFONT) SendMessageW (w, WM_GETFONT, 0, 0);
            if (!log_font && df && GetObjectW (df, sizeof(lf), &lf)) {
                wcscpy (lf.lfFaceName, L"Consolas");
                log_font = CreateFontIndirectW (&lf);
            }
            if (log_font)
                SendDlgItemMessageW (w, IDC_LOG, WM_SETFONT, (WPARAM) log_font, FALSE);
            SendDlgItemMessageW (w, IDC_LOG, EM_SETLIMITTEXT, 0, 0);
            followLog (w, TRUE);
            SetTimer (w, 2, 500, NULL);
        }
        SetForegroundWindow (w);
        if (!job)
            SetTimer (w, 1, 300, NULL);                 // check() is not running yet so listen here
        return (TRUE);

    case WM_TIMER:
        if (wp == 2)
            followLog (w, FALSE);
        else if (WaitForSingleObject (asks[ASK_QUIT], 0) == WAIT_OBJECT_0)
            EndDialog (w, 0);
        else if (WaitForMultipleObjects (2, asks, FALSE, 0) != WAIT_TIMEOUT)
            SetForegroundWindow (w);
        return (TRUE);

    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            wchar_t be[128];
            GetDlgItemTextW (w, IDC_BACKEND, be, 128);
            if (!fixBackend (be, 128)) {
                say (MB_ICONWARNING, L"Please enter the server as name:port, for example %ls", DEF_BACKEND);
                SetFocus (GetDlgItem (w, IDC_BACKEND));
                return (TRUE);
            }
            int i = (int) SendDlgItemMessageW (w, IDC_SCRSIZE, CB_GETCURSEL, 0, 0);
            const wchar_t *sz = i >= 0 && i < N_SIZES ? sizes[i].size : DEF_SIZE;
            BOOL restart = wcscmp (sz, cfg_size) || wcscmp (be, cfg_backend);
            wcscpy (cfg_size, sz);
            wcscpy (cfg_backend, be);
            cfg_keep = IsDlgButtonChecked (w, IDC_KEEP) == BST_CHECKED;
            saveSettings();
            if (!packaged)
                setAutostart (IsDlgButtonChecked (w, IDC_AUTOSTART) == BST_CHECKED);
            EndDialog (w, restart ? 2 : 1);
            return (TRUE);
        }
        if (LOWORD(wp) == IDCANCEL) {
            EndDialog (w, 0);
            return (TRUE);
        }
        if (LOWORD(wp) == IDC_HOLD && IsDlgButtonChecked (w, IDC_HOLD) != BST_CHECKED) {
            // scrolling again: catch up now rather than at the next line
            SendDlgItemMessageW (w, IDC_LOG, WM_VSCROLL, SB_BOTTOM, 0);
            return (TRUE);
        }
        break;

    case WM_DESTROY:
        settings_w = NULL;
        break;
    }
    return (FALSE);
}

static void settings (void)
{
    if (settings_w) {
        SetForegroundWindow (settings_w);
        return;
    }
    view_closed = FALSE;
    INT_PTR what = DialogBoxParamW (inst, MAKEINTRESOURCEW(IDD_SETTINGS), NULL, settingsProc, 0);
    if (!IsWindow (main_w))
        return;                                         // quit while we were open
    if (what == 2) {
        // new size or server so start over
        showStarting (TRUE);
        closeView();
        stopEngine (TRUE);
        if (!startEngine())
            quit();
    } else if (view_closed && !cfg_keep)
        quit();
}

/***** main window, never seen *****/

/* a few times a second, see what has changed
 */
static void check (void)
{
    ULONGLONG now = GetTickCount64();

    // asked to do something by another copy of us, eg, started again or being updated?
    if (WaitForSingleObject (asks[ASK_QUIT], 0) == WAIT_OBJECT_0) {
        if (settings_w)
            EndDialog (settings_w, 0);
        quit();
        return;
    }
    if (WaitForSingleObject (asks[ASK_SETTINGS], 0) == WAIT_OBJECT_0)
        PostMessageW (main_w, WM_COMMAND2, IDM_SETTINGS, 0);
    if (WaitForSingleObject (asks[ASK_OPEN], 0) == WAIT_OBJECT_0)
        want_view = TRUE;

    // engine gone? HamClock has an Exit of its own so that is fine once it was up
    if (job && !engineAlive()) {
        BOOL was_ready = engine_ready;
        stopEngine (FALSE);
        showStarting (FALSE);
        if (!was_ready)
            say (MB_ICONERROR, L"HamClock stopped before it finished starting.\n\nDetails are in\n%ls\\start-log.txt\nand\n"
                               L"%ls\\data\\diagnostic-log.txt", data_dir, data_dir);
        quit();
        return;
    }

    // engine ready for the first time?
    if (job && !engine_ready) {
        if (ask (live_port, "live.html", 200)) {
            engine_ready = TRUE;
            showStarting (FALSE);

            // once: Windows 11 hides a new notification area icon, so say where the menu is
            if (!GetPrivateProfileIntW (APP, L"ToldMenu", 0, ini)) {
                tray (NIM_MODIFY, L"HamClock is running. For Settings, the log and the upload pages, right-click its icon "
                                  L"next to the clock. If it isn't there, click ^ first.");
                WritePrivateProfileStringW (APP, L"ToldMenu", L"1", ini);
            }
        } else if (now - engine_t0 > START_TO) {
            showStarting (FALSE);
            stopEngine (FALSE);
            say (MB_ICONERROR, L"HamClock is taking too long to start.\n\nDetails are in\n%ls\\data\\diagnostic-log.txt", data_dir);
            quit();
            return;
        }
    }

    // HamClock opens its RESTful port once its Setup is done: until then nothing listens, so this costs nothing
    if (job && engine_ready && !rest_ready)
        rest_ready = ask (rest_port, "get_time.txt", 200);

    // show it, but do not cover Settings
    if (want_view && engine_ready && !settings_w) {
        want_view = FALSE;
        openView();
    }

    // window closed? if it went right away then some other copy of the browser took it over, keep looking for that
    BOOL had_view = view != NULL;
    if (!viewAlive() && had_view) {
        BOOL closed = now - view_t0 > VIEW_MIN;
        CloseHandle (view);
        view = NULL;
        if (closed && settings_w)
            view_closed = TRUE;                         // settings() will see to it
        else if (closed) {
            if (!cfg_keep)
                quit();
            else if (!told_keep) {
                told_keep = TRUE;
                tray (NIM_MODIFY, L"HamClock is still running. Double-click this icon to open it again.");
            }
        }
    } else if (view)
        EnumWindows (eachView, 2);
}

static LRESULT CALLBACK mainProc (HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == taskbar_msg && taskbar_msg) {
        tray (NIM_ADD, NULL);
        return (0);
    }

    switch (msg) {
    case WM_TIMER:
        KillTimer (w, 1);                               // might stop to ask something
        check();
        if (IsWindow (w))
            SetTimer (w, 1, 300, NULL);
        return (0);

    case WM_TRAY:
        if (lp == WM_LBUTTONDBLCLK || lp == WM_LBUTTONUP)
            PostMessageW (w, WM_COMMAND2, IDM_OPEN, 0);
        else if (lp == WM_RBUTTONUP)
            trayMenu();
        return (0);

    case WM_COMMAND:
    case WM_COMMAND2:
        switch (LOWORD(wp)) {
        case IDM_OPEN:
            want_view = TRUE;                           // check() will do it
            break;
        case IDM_SETTINGS:
            settings();
            break;
        case IDM_ADIF:
        case IDM_PARKS:
        case IDM_ANTENNAS: {
            // HamClock's page in the usual browser: the HamClock window has no address bar to go there
            wchar_t url[100];
            swprintf (url, 100, L"http://127.0.0.1:%d/%ls", rest_port, LOWORD(wp) == IDM_ADIF ? L"adif.html"
                                        : LOWORD(wp) == IDM_PARKS ? L"parks.html" : L"antennas.html");
            ShellExecuteW (NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
            break;
        }
        case IDM_VIEWLOG:
        case IDM_LOGFOLDER: {
            // in the program the user has for .txt files, or in File Explorer
            wchar_t path[MAX_PATH];
            swprintf (path, MAX_PATH, LOWORD(wp) == IDM_VIEWLOG ? L"%ls\\data\\diagnostic-log.txt" : L"%ls\\data",
                                        data_dir);
            if ((INT_PTR) ShellExecuteW (NULL, L"open", path, NULL, NULL, SW_SHOWNORMAL) <= 32)
                say (MB_ICONINFORMATION, L"There is no log yet at\n%ls", path);
            break;
        }
        case IDM_QUIT:
            if (settings_w)
                EndDialog (settings_w, 0);
            quit();
            break;
        }
        return (0);

    case WM_ENDSESSION:
        if (wp)
            stopEngine (FALSE);
        return (0);

    case WM_DESTROY:
        KillTimer (w, 1);
        tray (NIM_DELETE, NULL);
        PostQuitMessage (0);
        return (0);
    }
    return (DefWindowProcW (w, msg, wp, lp));
}

int WINAPI wWinMain (HINSTANCE h, HINSTANCE prev, LPWSTR args, int show)
{
    (void)prev; (void)show;
    inst = h;
    BOOL uninstall = wcsstr (args, L"--uninstall") != NULL;
    BOOL want_quit = uninstall || wcsstr (args, L"--quit") != NULL;
    BOOL want_settings = wcsstr (args, L"--settings") != NULL;

    if (uninstall)
        setAutostart (FALSE);

    // pass request along if already running
    for (int i = 0; i < N_ASK; i++)
        asks[i] = CreateEventW (NULL, FALSE, FALSE, ask_names[i]);
    HANDLE mutex = CreateMutexW (NULL, TRUE, MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        AllowSetForegroundWindow (ASFW_ANY);
        SetEvent (asks[want_quit ? ASK_QUIT : want_settings ? ASK_SETTINGS : ASK_OPEN]);
        if (want_quit)
            WaitForSingleObject (mutex, 20000);
        return (0);
    }
    if (want_quit)
        return (0);

    // where things are
    UINT32 name_len = 0;
    packaged = GetCurrentPackageFullName (&name_len, NULL) != APPMODEL_ERROR_NO_PACKAGE;
    GetModuleFileNameW (NULL, prog_dir, MAX_PATH);
    PathRemoveFileSpecW (prog_dir);
    // in a package, the folder Windows really uses for it, so File Explorer, Notepad and our messages find it too
    wchar_t *local = NULL;
    if (SHGetKnownFolderPath (&FOLDERID_LocalAppData, KF_FLAG_CREATE | (packaged ? KF_FLAG_RETURN_FILTER_REDIRECTION_TARGET : 0),
                                        NULL, &local) != S_OK) {
        say (MB_ICONERROR, L"Can not find your AppData folder.");
        return (1);
    }
    swprintf (data_dir, MAX_PATH, L"%ls\\HamClock", local);
    CoTaskMemFree (local);
    SHCreateDirectoryExW (NULL, data_dir, NULL);
    swprintf (ini, MAX_PATH, L"%ls\\HamClock.ini", data_dir);

    WSADATA wsa;
    WSAStartup (MAKEWORD(2,2), &wsa);
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx (&icc);
    loadSettings();

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = mainProc;
    wc.hInstance = inst;
    wc.lpszClassName = WCLASS;
    wc.hIcon = LoadIconW (inst, MAKEINTRESOURCEW(IDI_APP));
    RegisterClassW (&wc);
    taskbar_msg = RegisterWindowMessageW (L"TaskbarCreated");
    main_w = CreateWindowExW (0, WCLASS, APP, WS_OVERLAPPED, 0, 0, 0, 0, NULL, NULL, inst, NULL);

    // just want to change something before starting? cancel means do not start
    if (want_settings && DialogBoxParamW (inst, MAKEINTRESOURCEW(IDD_SETTINGS), NULL, settingsProc, 0) <= 0)
        return (0);

    tray (NIM_ADD, NULL);
    showStarting (TRUE);
    closeView();                                        // in case one was left from before
    if (startEngine())
        SetTimer (main_w, 1, 300, NULL);
    else
        quit();

    MSG m;
    while (GetMessageW (&m, NULL, 0, 0) > 0) {
        TranslateMessage (&m);
        DispatchMessageW (&m);
    }

    WSACleanup();
    ReleaseMutex (mutex);
    CloseHandle (mutex);
    return (0);
}
