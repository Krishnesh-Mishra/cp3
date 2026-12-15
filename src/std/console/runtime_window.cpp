// Keep the Windows GUI import out of programs that only print to the console.
#include "cp3/std/console.hpp"

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace cp3::runtime::console {

// D76: hide/show the process's own console window. Windows only, and a
// documented no-op when the process has no console window (GetConsoleWindow
// returns NULL: piped output, a service). Never throws; the window's contents
// and the event loop are untouched, so printing continues into the hidden
// buffer.
void hide() {
#if defined(_WIN32)
    if (HWND window = GetConsoleWindow()) {
        ShowWindow(window, SW_HIDE);
    }
#endif
}

void show() {
#if defined(_WIN32)
    if (HWND window = GetConsoleWindow()) {
        ShowWindow(window, SW_SHOW);
    }
#endif
}

}  // namespace cp3::runtime::console
