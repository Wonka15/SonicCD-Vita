#include "RetroEngine.hpp"

// 🟢 HOW IT WORKS: see FastScreen.hpp. Each frame goes: memory -> small texture -> screen.

#if RETRO_USING_SDL2 && !RETRO_USING_OPENGL

#if RETRO_PLATFORM == RETRO_VITA
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>
#endif

// The graphics chip may still be reading the last picture, so take turns between three.
#define FRAME_COUNT 3
static SDL_Texture *frames[FRAME_COUNT];
static SDL_Texture *sharpTarget = NULL; // The picture enlarged 2x with hard edges, for "sharp" scaling.
static int nextFrame            = 0;

bool showSpeed = false;
static Uint64 partStart[SPEED_PART_COUNT];
static Uint64 partTotal[SPEED_PART_COUNT];
static float partShown[SPEED_PART_COUNT]; // Average milliseconds, updated twice a second.
static float fpsShown = 0, worstShown = 0;

bool InitFastScreen()
{
    for (int i = 0; i < FRAME_COUNT; ++i) {
        frames[i] = SDL_CreateTexture(Engine.renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, SCREEN_XSIZE, SCREEN_YSIZE);
        if (!frames[i]) {
            PrintLog("ERROR: failed to create frame texture: %s", SDL_GetError());
            return false;
        }
        SDL_SetTextureBlendMode(frames[i], SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(frames[i], SDL_ScaleModeNearest);
    }

    sharpTarget = SDL_CreateTexture(Engine.renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, SCREEN_XSIZE * 2, SCREEN_YSIZE * 2);
    if (sharpTarget) {
        SDL_SetTextureBlendMode(sharpTarget, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(sharpTarget, SDL_ScaleModeLinear);
    }

    // 🔴 DEBUG: SDL 2.32 forgets that GXM can wait for the screen, and adds a second, guessed wait of its own. That
    // makes the frame rate uneven. Asking again here turns the guess off.
    SDL_RenderSetVSync(Engine.renderer, Engine.vsync ? 1 : 0);

    SDL_RenderSetLogicalSize(Engine.renderer, 0, 0); // We work out every position ourselves.
    return true;
}

void ReleaseFastScreen()
{
    for (int i = 0; i < FRAME_COUNT; ++i) {
        if (frames[i])
            SDL_DestroyTexture(frames[i]);
        frames[i] = NULL;
    }
    if (sharpTarget)
        SDL_DestroyTexture(sharpTarget);
    sharpTarget = NULL;
}

// 🟢 The biggest rectangle with the picture's shape that fits the screen, centered.
static SDL_Rect FitToScreen(float width, float height, bool wholeSteps)
{
    int screenW = 0, screenH = 0;
    SDL_GetRendererOutputSize(Engine.renderer, &screenW, &screenH);
    float scale = fminf(screenW / width, screenH / height);
    if (wholeSteps && scale >= 1.0f)
        scale = floorf(scale);

    SDL_Rect rect;
    rect.w = (int)(width * scale + 0.5f);
    rect.h = (int)(height * scale + 0.5f);
    // Within 2 dots of the edge? Fill it, so no thin line is left at the side.
    if (!wholeSteps && screenW - rect.w <= 2)
        rect.w = screenW;
    if (!wholeSteps && screenH - rect.h <= 2)
        rect.h = screenH;
    rect.x = (screenW - rect.w) / 2;
    rect.y = (screenH - rect.h) / 2;
    return rect;
}

// ---- Speed counter -------------------------------------------------------------------------------------------------

void SpeedBegin(int part) { partStart[part] = SDL_GetPerformanceCounter(); }
void SpeedEnd(int part) { partTotal[part] += SDL_GetPerformanceCounter() - partStart[part]; }

// 🟣 BEGINNER TIP: each character is 3 wide and 5 tall. Every number is one row: 4 = left dot, 2 = middle, 1 = right.
static const struct {
    char letter;
    byte rows[5];
} speedFont[] = {
    { '0', { 7, 5, 5, 5, 7 } }, { '1', { 2, 6, 2, 2, 7 } }, { '2', { 7, 1, 7, 4, 7 } }, { '3', { 7, 1, 3, 1, 7 } }, { '4', { 5, 5, 7, 1, 1 } },
    { '5', { 7, 4, 7, 1, 7 } }, { '6', { 7, 4, 7, 5, 7 } }, { '7', { 7, 1, 2, 2, 2 } }, { '8', { 7, 5, 7, 5, 7 } }, { '9', { 7, 5, 7, 1, 7 } },
    { '.', { 0, 0, 0, 0, 2 } }, { 'A', { 7, 5, 7, 5, 5 } }, { 'D', { 6, 5, 5, 5, 6 } }, { 'E', { 7, 4, 6, 4, 7 } }, { 'F', { 7, 4, 6, 4, 4 } },
    { 'G', { 7, 4, 5, 5, 7 } }, { 'H', { 5, 5, 7, 5, 5 } }, { 'M', { 5, 7, 7, 5, 5 } }, { 'O', { 7, 5, 5, 5, 7 } }, { 'P', { 7, 5, 7, 4, 4 } },
    { 'R', { 6, 5, 6, 5, 5 } }, { 'S', { 7, 4, 7, 1, 7 } }, { 'T', { 7, 2, 2, 2, 2 } }, { 'W', { 5, 5, 7, 7, 5 } },
};

static void DrawSpeedText(const char *text, int x, int y, int size)
{
    for (; *text; ++text, x += size * 4) {
        for (unsigned f = 0; f < sizeof(speedFont) / sizeof(speedFont[0]); ++f) {
            if (speedFont[f].letter != *text)
                continue;
            for (int row = 0; row < 5; ++row) {
                for (int column = 0; column < 3; ++column) {
                    if (speedFont[f].rows[row] & (4 >> column)) {
                        SDL_Rect dot = { x + column * size, y + row * size, size, size };
                        SDL_RenderFillRect(Engine.renderer, &dot);
                    }
                }
            }
        }
    }
}

static void CountFrame()
{
    static Uint64 windowStart = 0, lastFrame = 0, worst = 0;
    static int count = 0;
    Uint64 now       = SDL_GetPerformanceCounter();
    float toMs       = 1000.0f / SDL_GetPerformanceFrequency();
    if (!windowStart)
        windowStart = lastFrame = now;
    if (now - lastFrame > worst)
        worst = now - lastFrame;
    lastFrame = now;
    ++count;

    float passed = (now - windowStart) * toMs;
    if (passed < 500.0f)
        return;
    fpsShown   = count * 1000.0f / passed;
    worstShown = worst * toMs;
    for (int p = 0; p < SPEED_PART_COUNT; ++p) {
        partShown[p] = partTotal[p] * toMs / count;
        partTotal[p] = 0;
    }
    windowStart = now;
    worst       = 0;
    count       = 0;

    // Written to log.txt too, when EngineDebugMode is on in settings.ini.
    static int logWait = 0;
    if (engineDebugMode && ++logWait >= 4) {
        logWait = 0;
        PrintLog("[speed] %.1f fps, worst %.1f ms | game %.1f draw %.1f show %.1f | stage %s", fpsShown, worstShown, partShown[SPEED_GAME],
                 partShown[SPEED_DRAW], partShown[SPEED_SHOW], currentStageFolder);
    }
}

static void DrawSpeed()
{
    SDL_SetRenderDrawBlendMode(Engine.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(Engine.renderer, 0, 0, 0, 170);
    SDL_Rect box = { 8, 8, 176, 108 };
    SDL_RenderFillRect(Engine.renderer, &box);
    if (fpsShown >= 59.0f)
        SDL_SetRenderDrawColor(Engine.renderer, 110, 255, 140, 255);
    else
        SDL_SetRenderDrawColor(Engine.renderer, 255, 190, 80, 255);

    static const char *names[] = { "GAME", "DRAW", "SHOW" };
    char line[32];
    snprintf(line, sizeof(line), "FPS  %.1f", fpsShown);
    DrawSpeedText(line, 16, 16, 4);
    for (int p = 0; p < SPEED_PART_COUNT; ++p) {
        snprintf(line, sizeof(line), "%s %.1f", names[p], partShown[p]);
        DrawSpeedText(line, 16, 42 + p * 18, 3);
    }
    snprintf(line, sizeof(line), "WORST %.1f", worstShown);
    DrawSpeedText(line, 16, 96, 3);
}

// ---- Showing the picture -------------------------------------------------------------------------------------------

void ShowFastScreen(float brightness)
{
    SDL_Renderer *renderer = Engine.renderer;
    SDL_Rect place;

    if (Engine.gameMode == ENGINE_VIDEOWAIT) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        place = FitToScreen(SCREEN_YSIZE * videoAR, SCREEN_YSIZE, false);
        if (Engine.videoBuffer)
            SDL_RenderCopy(renderer, Engine.videoBuffer, NULL, &place);
        brightness = 1.0f - fadeMode / 255.0f;
    }
    else {
        SDL_Texture *frame = frames[nextFrame];
        nextFrame          = (nextFrame + 1) % FRAME_COUNT;
        SDL_UpdateTexture(frame, NULL, Engine.frameBuffer, GFX_LINESIZE * sizeof(ushort));

        // ScalingMode in settings.ini: 0 = exact dots, 1 = whole steps only, 2 = sharp, 3 = smooth.
        bool wholeSteps = Engine.scalingMode == 1;
        bool sharp      = Engine.scalingMode == 2 && sharpTarget;
        SDL_SetTextureScaleMode(frame, Engine.scalingMode == 3 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        if (sharp) {
            SDL_SetRenderTarget(renderer, sharpTarget);
            SDL_RenderCopy(renderer, frame, NULL, NULL);
            SDL_SetRenderTarget(renderer, NULL);
        }
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        place = FitToScreen(SCREEN_XSIZE, SCREEN_YSIZE, wholeSteps);
        SDL_RenderCopy(renderer, sharp ? sharpTarget : frame, NULL, &place);
    }

    if (brightness < 1.0f) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, (Uint8)(255 - fmaxf(brightness, 0.0f) * 255));
        SDL_RenderFillRect(renderer, NULL);
    }
    if (showSpeed)
        DrawSpeed();

    SDL_RenderPresent(renderer);
    CountFrame();
}

// ---- Second CPU core -----------------------------------------------------------------------------------------------

static SDL_sem *workReady = NULL, *workDone = NULL;
static void (*workToDo)(int) = NULL;

static int SecondCore(void *)
{
#if RETRO_PLATFORM == RETRO_VITA
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1);
#endif
    while (true) {
        SDL_SemWait(workReady);
        workToDo(1);
        SDL_SemPost(workDone);
    }
    return 0;
}

void RunOnTwoCores(void (*work)(int half))
{
    static bool tried         = false;
    static SDL_Thread *thread = NULL;
    if (!tried) {
        tried     = true;
        workReady = SDL_CreateSemaphore(0);
        workDone  = SDL_CreateSemaphore(0);
        if (workReady && workDone)
            thread = SDL_CreateThread(SecondCore, "SecondCore", NULL);
    }
    if (!thread) { // No second core? Then do both halves here.
        work(0);
        work(1);
        return;
    }
    workToDo = work;
    SDL_SemPost(workReady);
    work(0);
    SDL_SemWait(workDone);
}

#endif
