/* Standalone Windows player. SPDX-License-Identifier: GPL-3.0-or-later */
#define _WIN32_WINNT 0x0a00
#define UNICODE
#include <windows.h>
#include <mmsystem.h>
#include <string.h>
#include "player.h"

/* The DLL owns its frame only until the next poll. Retain a full-resolution
 * copy for repaints while paused and for rescaling during window drags. */
static uint8_t pixels[PC_WIDTH * PC_HEIGHT * 4];
static int ready;

static void paint(HWND window)
{
    static const BITMAPINFO bitmap = {
        .bmiHeader = {
            .biSize = sizeof(BITMAPINFOHEADER), .biWidth = PC_WIDTH,
            .biHeight = -PC_HEIGHT, .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB
        }
    };
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(window, &ps);
    RECT client;
    GetClientRect(window, &client);
    int w = client.right, h = client.bottom;
    if (w * PC_HEIGHT > h * PC_WIDTH) w = MulDiv(h, PC_WIDTH, PC_HEIGHT);
    else h = MulDiv(w, PC_HEIGHT, PC_WIDTH);
    if (ready && w > 0 && h > 0) {
        int x = (client.right - w) / 2, y = (client.bottom - h) / 2;
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchDIBits(dc, x, y, w, h, 0, 0, PC_WIDTH, PC_HEIGHT,
                      pixels, &bitmap, DIB_RGB_COLORS, SRCCOPY);
        ExcludeClipRect(dc, x, y, x + w, y + h);
    }
    FillRect(dc, &client, GetStockObject(BLACK_BRUSH));
    EndPaint(window, &ps);
}

static LRESULT CALLBACK desktop_proc(HWND window, UINT message, WPARAM key, LPARAM data)
{
    switch (message) {
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DPICHANGED: {
        const RECT *r = (const RECT *)data;
        SetWindowPos(window, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, key, data);
}

static HWND create_window(HINSTANCE instance)
{
    WNDCLASSW wc = {
        .style = CS_HREDRAW | CS_VREDRAW, .lpfnWndProc = desktop_proc,
        .hInstance = instance, .lpszClassName = L"DigammaDesktop",
        .hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1)), .hCursor = LoadCursorW(NULL, IDC_ARROW)
    };
    if (!RegisterClassW(&wc)) return NULL;
    POINT cursor = {0};
    GetCursorPos(&cursor);
    MONITORINFO monitor = {.cbSize = sizeof monitor};
    if (!GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor)) return NULL;
    RECT area = monitor.rcWork;
    int width = area.right - area.left, height = area.bottom - area.top;
    DWORD style = WS_OVERLAPPEDWINDOW;
    HWND window = CreateWindowW(wc.lpszClassName, L"Digamma", style, area.left, area.top,
                                100, 100, NULL, NULL, instance, NULL);
    if (!window) return NULL;

    /* Measure the frame on the chosen monitor before showing the window. */
    RECT border = {0};
    AdjustWindowRectExForDpi(&border, style, FALSE, 0, GetDpiForWindow(window));
    int dx = border.right - border.left, dy = border.bottom - border.top;
    int unit = min((width * 9 / 10 - dx) / 9, (height * 9 / 10 - dy) / 16);
    int w = 9 * unit + dx, h = 16 * unit + dy;
    SetWindowPos(window, NULL, area.left + (width - w) / 2, area.top + (height - h) / 2,
                 w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    return window;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    (void)previous;
    (void)command;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HWND window = create_window(instance);
    if (!window) return 1;
    ShowWindow(window, show);

    int active = 0;
    for (;;) {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) goto done;
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        int focused = GetForegroundWindow() == window && !IsIconic(window) && IsWindowVisible(window);
        if (focused != active) {
            active = focused;
            if (active) timeBeginPeriod(1);
            else {
                timeEndPeriod(1);
                digamma_update(0, NULL);
            }
        }
        if (active) {
            const uint8_t *frame = NULL;
            int result = digamma_update(1, &frame);
            if (result < 0) {
                DestroyWindow(window);
                break;
            }
            if (result > 0 && frame) {
                memcpy(pixels, frame, sizeof pixels);
                ready = 1;
                InvalidateRect(window, NULL, FALSE);
                UpdateWindow(window);
            }
        }
        MsgWaitForMultipleObjectsEx(0, NULL, active ? 4 : INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
done:
    if (active) timeEndPeriod(1);
    digamma_shutdown();
    return 0;
}
