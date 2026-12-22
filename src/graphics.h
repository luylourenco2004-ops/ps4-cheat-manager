#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>
#include <stddef.h>
#include <orbis/libkernel.h>
#include <orbis/VideoOut.h>
#include <orbis/Sysmodule.h>

// Packed RGB color used by every drawing helper.
struct Color
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

// Minimal 2D framebuffer helper (CPU rendering through SceVideoOut).
// Based on the OpenOrbis "graphics" sample (Scene2D).
class Scene2D
{
    int width;
    int height;
    int depth;
    int video;

    off_t directMemOff;
    size_t directMemAllocationSize;

    uintptr_t videoMemSP;
    void *videoMem;

    char **frameBuffers;
    OrbisKernelEqueue flipQueue;
    OrbisVideoOutBufferAttribute attr;

    int frameBufferSize;
    int frameBufferCount;

    int activeFrameBufferIdx;

    bool initFlipQueue();
    bool allocateFrameBuffers(int num);
    char *allocateDisplayMem(size_t size);
    bool allocateVideoMem(size_t size, int alignment);
    void deallocateVideoMem();

public:
    Scene2D(int w, int h, int pixelDepth);
    ~Scene2D();

    bool Init(size_t memSize, int numFrameBuffers);

    void SetActiveFrameBuffer(int index);
    void SubmitFlip(int frameID);
    void FrameWait(int frameID);
    void FrameBufferSwap();
    void FrameBufferFill(Color color);

    void DrawPixel(int x, int y, Color color);
    void DrawRectangle(int x, int y, int w, int h, Color color);
    // Same as DrawRectangle but clips to the screen and encodes the color once.
    void FillRectangle(int x, int y, int w, int h, Color color);
    void DrawLine(int x0, int y0, int x1, int y1, Color color);
    void DrawCircle(int cx, int cy, int r, int thickness, Color color);
};

#endif
