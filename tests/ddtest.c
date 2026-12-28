/* Prueft ddraw.dll (fixchilds=5) ohne das Spiel: Fenster mit Kindfenster der Klasse "TDXDraw", 800x600x16,
   20 s lang Bilder zeichnen; danach muss das Kind das Bild zeigen und der Speicher darf nicht wachsen. */
#define INITGUID
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>

typedef struct { DWORD cb, faults; SIZE_T peakws, ws, a, b, c, d, pagefile, peakpf; } PMC;
static SIZE_T mem(void)
{
    static BOOL (WINAPI *f)(HANDLE, PMC *, DWORD);
    if (!f) f = (void *)GetProcAddress(LoadLibraryA("psapi.dll"), "GetProcessMemoryInfo");
    PMC p = { sizeof p }; f(GetCurrentProcess(), &p, sizeof p); return p.pagefile / 1024;
}

int main(int argc, char **argv)
{
    int secs = argc > 1 ? atoi(argv[1]) : 20, bad = 0;
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "TMainForm"; RegisterClassA(&wc); wc.lpszClassName = "TDXDraw"; RegisterClassA(&wc);
    HWND w = CreateWindowA("TMainForm", "ddtest", WS_POPUP | WS_VISIBLE, 0, 0, 800, 600, NULL, NULL, wc.hInstance, NULL);
    HWND c = CreateWindowA("TDXDraw", "", WS_CHILD | WS_VISIBLE, 200, 0, 600, 600, w, NULL, wc.hInstance, NULL);
    IDirectDraw *d1; IDirectDraw7 *dd; IDirectDrawSurface7 *prim;
    if (DirectDrawCreate(NULL, &d1, NULL) || IDirectDraw_QueryInterface(d1, &IID_IDirectDraw7, (void **)&dd)) return puts("FEHLER ddraw"), 1;
    IDirectDraw7_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    IDirectDraw7_SetDisplayMode(dd, 800, 600, 16, 0, 0);
    DDSURFACEDESC2 sd = { sizeof sd }; sd.dwFlags = DDSD_CAPS; sd.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE;
    if (IDirectDraw7_CreateSurface(dd, &sd, &prim, NULL)) return puts("FEHLER primary"), 1;
    DWORD t0 = GetTickCount(), frames = 0; SIZE_T m0 = 0; MSG m;
    while (GetTickCount() - t0 < (DWORD)secs * 1000) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        DDBLTFX fx = { sizeof fx }; fx.dwFillColor = 0xF800;
        IDirectDrawSurface7_Blt(prim, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
        HDC dc; if (!IDirectDrawSurface7_GetDC(prim, &dc)) { SetTextColor(dc, 0xffffff); TextOutA(dc, 300, 300, "Test", 4); IDirectDrawSurface7_ReleaseDC(prim, dc); }
        frames++; Sleep(10);
        if (!m0 && GetTickCount() - t0 > 4000) m0 = mem();
    }
    SIZE_T m1 = mem(); HDC dc = GetDC(c); COLORREF px = GetPixel(dc, 500, 500); ReleaseDC(c, dc);
    printf("%s Kind zeigt das Bild (%06lx)\n", (px & 255) > 200 && !(px & 0xff00) ? "ok    " : (bad++, "FEHLER"), px);
    printf("%s Speicher nach 4 s %lu KB, nach %d s %lu KB, %lu Bilder\n", m1 < m0 + 300 ? "ok    " : (bad++, "FEHLER"),
           (unsigned long)m0, secs, (unsigned long)m1, frames);
    puts(bad ? "FEHLER" : "ALLES OK");
    return bad;
}
