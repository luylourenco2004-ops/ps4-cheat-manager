#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

#include "graphics.h"

Scene2D::Scene2D(int w, int h, int pixelDepth)
{
    this->width = w;
    this->height = h;
    this->depth = pixelDepth;
    this->frameBufferSize = this->width * this->height * this->depth;
    this->activeFrameBufferIdx = 0;
    this->frameBuffers = 0;
}

Scene2D::~Scene2D()
{
    deallocateVideoMem();
}

bool Scene2D::Init(size_t memSize, int numFrameBuffers)
{
    this->video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, 0);
    this->videoMem = NULL;

    if (this->video < 0)
        return false;

    if (!initFlipQueue())
        return false;

    if (!allocateVideoMem(memSize, 0x200000))
        return false;

    if (!allocateFrameBuffers(numFrameBuffers))
        return false;

    sceVideoOutSetFlipRate(this->video, 0);
    return true;
}

bool Scene2D::initFlipQueue()
{
    int rc = sceKernelCreateEqueue(&flipQueue, "cheat manager flip queue");
    if (rc < 0)
        return false;

    sceVideoOutAddFlipEvent(flipQueue, this->video, 0);
    return true;
}

bool Scene2D::allocateFrameBuffers(int num)
{
    this->frameBuffers = new char *[num];

    for (int i = 0; i < num; i++)
        this->frameBuffers[i] = this->allocateDisplayMem(frameBufferSize);

    // Set SRGB pixel format
    sceVideoOutSetBufferAttribute(&this->attr, 0x80000000, 1, 0, this->width, this->height, this->width);

    return (sceVideoOutRegisterBuffers(this->video, 0, (void **)this->frameBuffers, num, &this->attr) == 0);
}

char *Scene2D::allocateDisplayMem(size_t size)
{
    char *allocatedPtr = (char *)videoMemSP;
    videoMemSP += size;
    return allocatedPtr;
}

bool Scene2D::allocateVideoMem(size_t size, int alignment)
{
    int rc;

    this->directMemAllocationSize = (size + alignment - 1) / alignment * alignment;

    rc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), this->directMemAllocationSize, alignment, 3, &this->directMemOff);
    if (rc < 0)
    {
        this->directMemAllocationSize = 0;
        return false;
    }

    rc = sceKernelMapDirectMemory(&this->videoMem, this->directMemAllocationSize, 0x33, 0, this->directMemOff, alignment);
    if (rc < 0)
    {
        sceKernelReleaseDirectMemory(this->directMemOff, this->directMemAllocationSize);
        this->directMemOff = 0;
        this->directMemAllocationSize = 0;
        return false;
    }

    this->videoMemSP = (uintptr_t)this->videoMem;
    return true;
}

void Scene2D::deallocateVideoMem()
{
    if (this->directMemAllocationSize != 0)
        sceKernelReleaseDirectMemory(this->directMemOff, this->directMemAllocationSize);

    this->videoMem = 0;
    this->videoMemSP = 0;
    this->directMemOff = 0;
    this->directMemAllocationSize = 0;

    delete[] this->frameBuffers;
    this->frameBuffers = 0;
}

void Scene2D::SetActiveFrameBuffer(int index)
{
    this->activeFrameBufferIdx = index;
}

void Scene2D::SubmitFlip(int frameID)
{
    sceVideoOutSubmitFlip(this->video, this->activeFrameBufferIdx, ORBIS_VIDEO_OUT_FLIP_VSYNC, frameID);
}

void Scene2D::FrameWait(int frameID)
{
    OrbisKernelEvent evt;
    int count;

    if (this->video == 0)
        return;

    for (;;)
    {
        OrbisVideoOutFlipStatus flipStatus;

        sceVideoOutGetFlipStatus(video, &flipStatus);

        if (flipStatus.flipArg == frameID)
            break;

        if (sceKernelWaitEqueue(this->flipQueue, &evt, 1, &count, 0) != 0)
            break;
    }
}

void Scene2D::FrameBufferSwap()
{
    this->activeFrameBufferIdx = (this->activeFrameBufferIdx + 1) % 2;
}

void Scene2D::FrameBufferFill(Color color)
{
    FillRectangle(0, 0, this->width, this->height, color);
}

void Scene2D::DrawPixel(int x, int y, Color color)
{
    int pixel = (y * this->width) + x;

    uint32_t encodedColor = 0x80000000 + (color.r << 16) + (color.g << 8) + color.b;
    ((uint32_t *)this->frameBuffers[this->activeFrameBufferIdx])[pixel] = encodedColor;
}

void Scene2D::DrawRectangle(int x, int y, int w, int h, Color color)
{
    for (int yPos = y; yPos < y + h; yPos++)
    {
        for (int xPos = x; xPos < x + w; xPos++)
        {
            DrawPixel(xPos, yPos, color);
        }
    }
}

void Scene2D::FillRectangle(int x, int y, int w, int h, Color color)
{
    if (x < 0)
    {
        w += x;
        x = 0;
    }
    if (y < 0)
    {
        h += y;
        y = 0;
    }
    if (x + w > this->width)
        w = this->width - x;
    if (y + h > this->height)
        h = this->height - y;

    if (w <= 0 || h <= 0)
        return;

    uint32_t encodedColor = 0x80000000 + (color.r << 16) + (color.g << 8) + color.b;
    uint32_t *buffer = (uint32_t *)this->frameBuffers[this->activeFrameBufferIdx];

    for (int yPos = y; yPos < y + h; yPos++)
    {
        uint32_t *row = buffer + (yPos * this->width) + x;
        for (int xPos = 0; xPos < w; xPos++)
            row[xPos] = encodedColor;
    }
}

void Scene2D::DrawLine(int x0, int y0, int x1, int y1, Color color)
{
    int dx = x1 - x0;
    int dy = y1 - y0;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;

    for (;;)
    {
        FillRectangle(x0, y0, 1, 1, color);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 > -dy)
        {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx)
        {
            err += dx;
            y0 += sy;
        }
    }
}

void Scene2D::DrawCircle(int cx, int cy, int r, int thickness, Color color)
{
    if (r <= 0)
        return;
    if (thickness < 1)
        thickness = 1;

    int x = r;
    int y = 0;
    int err = 1 - r;
    int half = thickness / 2;

    while (x >= y)
    {
        FillRectangle(cx + x - half, cy + y - half, thickness, thickness, color);
        FillRectangle(cx + y - half, cy + x - half, thickness, thickness, color);
        FillRectangle(cx - x - half, cy + y - half, thickness, thickness, color);
        FillRectangle(cx - y - half, cy + x - half, thickness, thickness, color);
        FillRectangle(cx + x - half, cy - y - half, thickness, thickness, color);
        FillRectangle(cx + y - half, cy - x - half, thickness, thickness, color);
        FillRectangle(cx - x - half, cy - y - half, thickness, thickness, color);
        FillRectangle(cx - y - half, cy - x - half, thickness, thickness, color);

        y++;
        if (err < 0)
        {
            err += 2 * y + 1;
        }
        else
        {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}
