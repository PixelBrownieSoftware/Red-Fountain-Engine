#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>

extern int main(int argc, char **argv);

/* Minimal PE entry point for the Win32/Wine build. It avoids the MinGW/MSVC
 * CRT startup objects while providing UTF-8 argc/argv through shell32. */
void reden_entry(void) {
    int wide_argc = 0;
    LPWSTR *wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
    char **argv = calloc((size_t)(wide_argc > 0 ? wide_argc : 1) + 1,
                         sizeof(char *));
    int argc = 0;
    if (argv && wide_argv) {
        for (int i = 0; i < wide_argc; i++) {
            int length = WideCharToMultiByte(CP_UTF8, 0, wide_argv[i], -1,
                                             NULL, 0, NULL, NULL);
            if (length <= 0) continue;
            char *text = malloc((size_t)length);
            if (!text) continue;
            WideCharToMultiByte(CP_UTF8, 0, wide_argv[i], -1,
                                text, length, NULL, NULL);
            argv[argc++] = text;
        }
        argv[argc] = NULL;
        LocalFree(wide_argv);
    }
    int code = main(argc, argv);
    fflush(NULL);
    if (argv) {
        for (int i = 0; i < argc; i++) free(argv[i]);
        free(argv);
    }
    ExitProcess((UINT)code);
}
#endif
