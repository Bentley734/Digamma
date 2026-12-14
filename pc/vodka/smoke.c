/* Smoke-test the actual mod DLL in a disposable process without starting
 * the game. The mod stays loaded until process exit just as in VODKA.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include <stdio.h>
#include <xinput.h>
#include <d3d12.h>

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    char path[MAX_PATH];
    DWORD n = GetFullPathNameA(argv[1], MAX_PATH, path, NULL);
    if (!n || n >= MAX_PATH) return 1;
    if (!LoadLibraryExA(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        fprintf(stderr, "Cannot load Digamma.dll (%lu)\n", GetLastError());
        return 1;
    }
    /* Probe for a device without allocating one. No app is open, so the
     * renderer should leave the desktop and the host's input alone. */
    HRESULT result = D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, NULL);
    XINPUT_STATE pad = {0};
    DWORD input = XInputGetState(0, &pad);
    GetAsyncKeyState(VK_F11);
    printf("Digamma loaded. Device query 0x%08lx, controller query %lu.\n",
           (unsigned long)result, input);
    return (input != ERROR_SUCCESS && input != ERROR_DEVICE_NOT_CONNECTED);
}
