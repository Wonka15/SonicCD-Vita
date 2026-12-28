#include "RetroEngine.hpp"

#if RETRO_PLATFORM == RETRO_VITA
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

// 🟢 HOW IT WORKS: things the PS Vita needs before the game starts: memory, a bigger stack and full speed.
extern "C" {
int _newlib_heap_size_user                    = 160 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize       = 2 * 1024 * 1024;
unsigned int sceUserMainThreadCpuAffinityMask = SCE_KERNEL_CPU_MASK_USER_0;
}

static void VitaFullSpeed()
{
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
}

static void VitaShowMissingData()
{
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Game files not found",
                             "Copy Data.rsdk from your own copy of Sonic CD to:\n\nux0:data/SonicCD/Data.rsdk\n\nThen start the game again.", NULL);
}
#endif

#if !RETRO_USE_ORIGINAL_CODE

#if RETRO_PLATFORM == RETRO_WIN && _MSC_VER
#include "Windows.h"
#endif

void parseArguments(int argc, char *argv[])
{
    for (int a = 0; a < argc; ++a) {
        const char *find = "";

        find = strstr(argv[a], "stage=");
        if (find) {
            int b = 0;
            int c = 6;
            while (find[c] && find[c] != ';') Engine.startSceneFolder[b++] = find[c++];
            Engine.startSceneFolder[b] = 0;
        }

        find = strstr(argv[a], "scene=");
        if (find) {
            int b = 0;
            int c = 6;
            while (find[c] && find[c] != ';') Engine.startSceneID[b++] = find[c++];
            Engine.startSceneID[b] = 0;
        }

        find = strstr(argv[a], "console=true");
        if (find) {
            engineDebugMode       = true;
            Engine.devMenu        = true;
            Engine.consoleEnabled = true;
#if RETRO_PLATFORM == RETRO_WIN && _MSC_VER
            AllocConsole();
            freopen_s((FILE **)stdin, "CONIN$", "w", stdin);
            freopen_s((FILE **)stdout, "CONOUT$", "w", stdout);
            freopen_s((FILE **)stderr, "CONOUT$", "w", stderr);
#endif
        }

        find = strstr(argv[a], "usingCWD=true");
        if (find) {
            usingCWD = true;
        }
    }
}
#endif

int main(int argc, char *argv[])
{
#if !RETRO_USE_ORIGINAL_CODE
    parseArguments(argc, argv);
#endif

#if RETRO_PLATFORM == RETRO_VITA
    VitaFullSpeed();
#endif

    Engine.Init();
#if RETRO_PLATFORM == RETRO_VITA
    if (!Engine.running) {
        VitaShowMissingData();
        sceKernelExitProcess(0);
    }
#endif
    Engine.Run();

#if RETRO_PLATFORM == RETRO_VITA
    sceKernelExitProcess(0);
#endif

#if !RETRO_USE_ORIGINAL_CODE
    if (Engine.consoleEnabled) {
#if RETRO_PLATFORM == RETRO_WIN && _MSC_VER
        FreeConsole();
#endif
    }
#endif

    return 0;
}
