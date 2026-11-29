/*
 * unload_test.c - unloads audioxt while its threads are running, as an engine
 * that quits with a sound engine still open does, and lives on for a while.
 * Until 0.1.2 a thread returned into the unloaded code and the process
 * crashed. Usage: audioxt_unload <library> engine|offline|capture|devices
 * Every device is miniaudio's silent one; "devices" lists the machine's.
 */
#if !defined(_WIN32)
    #define _POSIX_C_SOURCE 200809L
    #include <dlfcn.h>
    #include <time.h>
#else
    #include <windows.h>
#endif
#include <stdio.h>
#include <string.h>

static void nap(int ms)
{
#if defined(_WIN32)
    Sleep((DWORD)ms);
#else
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
#endif
}

static void *find(void *lib, const char *name)
{
#if defined(_WIN32)
    return (void *)GetProcAddress((HMODULE)lib, name);
#else
    return dlsym(lib, name);
#endif
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
#if defined(_WIN32)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    void *lib = (void *)LoadLibraryA(argv[1]);
#else
    void *lib = dlopen(argv[1], RTLD_NOW);
#endif
    if (!lib) { printf("cannot load %s\n", argv[1]); return 2; }
    int made = 0;
    if (!strcmp(argv[2], "capture")) {
        int (*open_)(int, const char *, int, int, double);
        int (*start)(int);
        *(void **)&open_ = find(lib, "aux_capture_open");
        *(void **)&start = find(lib, "aux_capture_start");
        if (open_ && start) { made = open_(-1, "s16", 44100, 1, 1.0); if (made) start(made); }
    } else if (!strcmp(argv[2], "devices")) {
        int (*list)(void);
        *(void **)&list = find(lib, "aux_device_scan");
        if (list) { list(); made = 1; }       /* none is an answer too */
    } else {
        int (*live)(int, int, int);
        int (*mixed)(int, int);
        *(void **)&live = find(lib, "aux_engine_create");
        *(void **)&mixed = find(lib, "aux_engine_create_offline");
        if (live && mixed) made = strcmp(argv[2], "offline") ? live(-1, 0, 0) : mixed(48000, 2);
    }
    if (!made) { printf("could not make the %s\n", argv[2]); return 2; }
    nap(100);
#if defined(_WIN32)
    FreeLibrary((HMODULE)lib);
#else
    dlclose(lib);
#endif
    nap(1000);
    printf("audioxt unload: %s, still running\n", argv[2]);
    return 0;
}
