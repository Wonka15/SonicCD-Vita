#ifndef FASTSCREEN_H
#define FASTSCREEN_H

// 🟢 HOW IT WORKS: shows the finished 424x240 picture on the screen, without OpenGL.
// The engine draws every frame into plain memory (Engine.frameBuffer). FastScreen copies it into a texture and lets
// the graphics chip stretch it. On the PS Vita, SDL2 does that by talking to GXM, Sony's own graphics system.
// 🔴 DEBUG: black screen but sound works? Look here first. Slow? Hold L and press SELECT for the speed numbers.

#if RETRO_USING_SDL2 && !RETRO_USING_OPENGL

bool InitFastScreen();                 // Makes the textures. Call once, after Engine.renderer exists.
void ShowFastScreen(float brightness); // Draws the current frame (or video) and waits for the screen. 1.0 = normal.
void ReleaseFastScreen();

// Speed counter. Wrap a piece of work in SpeedBegin/SpeedEnd and it gets its own line on the screen.
enum SpeedParts { SPEED_GAME, SPEED_DRAW, SPEED_SHOW, SPEED_PART_COUNT };
extern bool showSpeed;
void SpeedBegin(int part);
void SpeedEnd(int part);

// Runs work(0) here and work(1) on a second CPU core, and returns when both are done.
void RunOnTwoCores(void (*work)(int half));

#else
#define SpeedBegin(part)
#define SpeedEnd(part)
#endif

#endif // !FASTSCREEN_H
