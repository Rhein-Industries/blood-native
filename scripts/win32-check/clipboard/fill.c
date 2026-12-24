#include <windows.h>
#include <string.h>
/* fill.exe PROGRAM [full]: puts a text with a line break and letters beyond ASCII into the clipboard, or nothing, and then runs a
 * program that reads it. */
int main(int n, char **a) {
    static const wchar_t t[] = L"Gr\u00fc\u00dfe\r\naus \u4f60\u597d \U0001f600";
    if (!OpenClipboard(NULL)) return 3;
    EmptyClipboard();
    if (n > 2) { HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, sizeof t); memcpy(GlobalLock(m), t, sizeof t); GlobalUnlock(m); SetClipboardData(CF_UNICODETEXT, m); }
    CloseClipboard();
    STARTUPINFOA s = { sizeof s }; PROCESS_INFORMATION p;
    if (!CreateProcessA(NULL, a[1], NULL, NULL, TRUE, 0, NULL, NULL, &s, &p)) return 4;
    WaitForSingleObject(p.hProcess, 20000);
    return 0;
}
