/* Anzeige.exe - Land der Hoffnung (Windows): Fenster oder Vollbild waehlen.
 * Schreibt windowed=true/false in ddraw.ini im eigenen Ordner (cnc-ddraw).
 * Im Spiel schaltet Alt+Enter ebenfalls um. */
#include <windows.h>
#include <stdio.h>

static char ini[MAX_PATH];
static int choice = -1;   /* 0 Fenster, 1 Vollbild */

static int is_fullscreen(void)
{
    char v[16];
    GetPrivateProfileStringA("ddraw", "windowed", "true", v, sizeof v, ini);
    return !lstrcmpiA(v, "false");
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(w) == 1 || LOWORD(w) == 2) { choice = LOWORD(w) - 1; DestroyWindow(h); }
        else if (LOWORD(w) == IDCANCEL) DestroyWindow(h);
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)prev; (void)show;
    GetModuleFileNameA(NULL, ini, MAX_PATH);
    char *s = strrchr(ini, '\\'); s = s ? s + 1 : ini;
    snprintf(s, sizeof ini - (size_t)(s - ini), "ddraw.ini");
    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(NULL, "ddraw.ini nicht gefunden. Anzeige.exe muss im Spielordner neben START.exe liegen.",
                    "Land der Hoffnung", MB_ICONERROR);
        return 1;
    }

    /* Aufruf ohne Fenster: Anzeige.exe fenster | vollbild */
    if (cmd && *cmd) {
        if (!lstrcmpiA(cmd, "vollbild")) choice = 1;
        else if (!lstrcmpiA(cmd, "fenster")) choice = 0;
    } else {
        WNDCLASSA wc = {0};
        wc.lpfnWndProc = wndproc; wc.hInstance = inst; wc.lpszClassName = "LdhAnzeige";
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
        wc.hIcon = LoadIconA(NULL, IDI_APPLICATION);
        RegisterClassA(&wc);
        int W = 420, H = 190;
        RECT r = {0, 0, W, H};
        AdjustWindowRect(&r, WS_CAPTION | WS_SYSMENU, FALSE);
        int ww = r.right - r.left, wh = r.bottom - r.top;
        HWND h = CreateWindowA("LdhAnzeige", "Land der Hoffnung - Anzeige", WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                               (GetSystemMetrics(SM_CXSCREEN) - ww) / 2, (GetSystemMetrics(SM_CYSCREEN) - wh) / 2,
                               ww, wh, NULL, NULL, inst, NULL);
        HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        char text[300];
        snprintf(text, sizeof text,
                 "Wie soll das Spiel angezeigt werden?\n\nAktuell: %s\n\n"
                 "Im Spiel schaltet Alt+Enter jederzeit zwischen Fenster und Vollbild um.",
                 is_fullscreen() ? "Vollbild (800 x 600)" : "Fenster");
        HWND t = CreateWindowA("STATIC", text, WS_CHILD | WS_VISIBLE, 16, 14, W - 32, 100, h, NULL, inst, NULL);
        HWND b1 = CreateWindowA("BUTTON", "Fenster", WS_CHILD | WS_VISIBLE | WS_TABSTOP | (is_fullscreen() ? 0 : BS_DEFPUSHBUTTON),
                                16, H - 46, 120, 30, h, (HMENU)1, inst, NULL);
        HWND b2 = CreateWindowA("BUTTON", "Vollbild", WS_CHILD | WS_VISIBLE | WS_TABSTOP | (is_fullscreen() ? BS_DEFPUSHBUTTON : 0),
                                148, H - 46, 120, 30, h, (HMENU)2, inst, NULL);
        HWND b3 = CreateWindowA("BUTTON", "Abbrechen", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                W - 136, H - 46, 120, 30, h, (HMENU)IDCANCEL, inst, NULL);
        SendMessageA(t, WM_SETFONT, (WPARAM)f, 0); SendMessageA(b1, WM_SETFONT, (WPARAM)f, 0);
        SendMessageA(b2, WM_SETFONT, (WPARAM)f, 0); SendMessageA(b3, WM_SETFONT, (WPARAM)f, 0);
        SetFocus(is_fullscreen() ? b2 : b1);
        MSG msg;
        while (GetMessageA(&msg, NULL, 0, 0) > 0) {
            if (!IsDialogMessageA(h, &msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        }
    }
    if (choice >= 0 && !WritePrivateProfileStringA("ddraw", "windowed", choice ? "false" : "true", ini)) {
        MessageBoxA(NULL, "ddraw.ini konnte nicht geschrieben werden (Spielordner schreibgeschuetzt?).",
                    "Land der Hoffnung", MB_ICONERROR);
        return 1;
    }
    return 0;
}
