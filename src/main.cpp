// Cheat Manager - PS4 homebrew cheat installer for GoldHEN
// Builds with the OpenOrbis PS4 Toolchain.
//
// Installs ready-made GoldHEN cheat files (json/mc4) into
// /data/GoldHEN/cheats/<formato>. The cheats themselves are enabled in-game
// by holding Share (GoldHEN Cheat Menu).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include "graphics.h"
#include "font8x8_basic.h"
#include "cheats.h"

#define FRAME_WIDTH  1920
#define FRAME_HEIGHT 1080
#define FRAME_DEPTH  4

// GoldHEN looks for cheats in /data/GoldHEN/cheats/<format>/.
// Some setups expose the same location as /user/data/GoldHEN/cheats/.
static const char *kCheatBases[] = {
    "/data/GoldHEN/cheats",
    "/user/data/GoldHEN/cheats",
};
static const int kCheatBaseCount = (int)(sizeof(kCheatBases) / sizeof(kCheatBases[0]));

static const Color kBg        = {14, 17, 28};
static const Color kPanel     = {24, 29, 46};
static const Color kPanelSel  = {36, 48, 80};
static const Color kAccent    = {86, 220, 128};
static const Color kText      = {235, 240, 250};
static const Color kMuted     = {130, 142, 170};
static const Color kWarn      = {255, 196, 84};
static const Color kError     = {255, 110, 110};

// ---------------------------------------------------------------------------
// Controller
// ---------------------------------------------------------------------------

static int g_pad = -1;

static bool initPad()
{
    if (g_pad >= 0)
        return true;

    if (scePadInit() != 0)
        return false;

    OrbisUserServiceInitializeParams param;
    memset(&param, 0, sizeof(param));
    param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&param);

    int userID = -1;
    if (sceUserServiceGetInitialUser(&userID) < 0)
        return false;

    g_pad = scePadOpen(userID, 0, 0, NULL);
    return g_pad >= 0;
}

static uint32_t readButtons()
{
    if (g_pad < 0)
        return 0;

    OrbisPadData data;
    memset(&data, 0, sizeof(data));

    if (scePadReadState(g_pad, &data) < 0)
        return 0;

    return data.buttons;
}

// ---------------------------------------------------------------------------
// File helpers
// ---------------------------------------------------------------------------

static bool fileExists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static bool ensureDir(const char *path)
{
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s", path);

    size_t len = strlen(tmp);
    if (len == 0 || len >= sizeof(tmp))
        return false;

    if (tmp[len - 1] == '/')
        tmp[len - 1] = '\0';

    for (char *p = tmp + 1; *p; p++)
    {
        if (*p == '/')
        {
            *p = '\0';
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
                return false;
            *p = '/';
        }
    }

    if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
        return false;

    struct stat st;
    if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode))
        return false;

    return true;
}

static void cheatPath(char *out, size_t outSize, const char *base, const CheatPack &pack)
{
    snprintf(out, outSize, "%s/%s/%s", base, pack.format, pack.filename);
}

static void cheatDir(char *out, size_t outSize, const char *base, const CheatPack &pack)
{
    snprintf(out, outSize, "%s/%s", base, pack.format);
}

static bool packInstalled(int index)
{
    char path[256];
    const CheatPack &pack = kCheatPacks[index];

    for (int i = 0; i < kCheatBaseCount; i++)
    {
        cheatPath(path, sizeof(path), kCheatBases[i], pack);
        if (fileExists(path))
            return true;
    }

    return false;
}

static bool installPack(int index, char *msg, size_t msgSize)
{
    const CheatPack &pack = kCheatPacks[index];
    size_t contentLen = strlen(pack.content);
    int lastErrno = 0;

    for (int i = 0; i < kCheatBaseCount; i++)
    {
        char dir[256];
        cheatDir(dir, sizeof(dir), kCheatBases[i], pack);

        if (!ensureDir(dir))
        {
            lastErrno = errno;
            continue;
        }

        char path[256];
        cheatPath(path, sizeof(path), kCheatBases[i], pack);

        FILE *f = fopen(path, "wb");
        if (!f)
        {
            lastErrno = errno;
            continue;
        }

        size_t written = fwrite(pack.content, 1, contentLen, f);
        int closeRc = fclose(f);

        if (written != contentLen || closeRc != 0)
        {
            lastErrno = errno;
            unlink(path);
            continue;
        }

        snprintf(msg, msgSize, "%s INSTALADO! ABRA O JOGO E SEGURE SHARE.", pack.title);
        return true;
    }

    snprintf(msg, msgSize, "ERRO AO INSTALAR (ERRNO %d). VERIFIQUE O GOLDHEN.", lastErrno);
    return false;
}

static bool removePack(int index, char *msg, size_t msgSize)
{
    const CheatPack &pack = kCheatPacks[index];
    bool removed = false;
    char path[256];

    for (int i = 0; i < kCheatBaseCount; i++)
    {
        cheatPath(path, sizeof(path), kCheatBases[i], pack);
        if (fileExists(path))
        {
            if (unlink(path) == 0)
                removed = true;
        }
    }

    if (removed)
        snprintf(msg, msgSize, "%s REMOVIDO.", pack.title);
    else
        snprintf(msg, msgSize, "NADA PARA REMOVER (%s).", pack.title);

    return removed;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

static int textWidth(const char *text, int scale)
{
    return (int)strlen(text) * 8 * scale;
}

static void drawText(Scene2D *scene, int x, int y, const char *text, int scale, Color color)
{
    for (const char *p = text; *p; p++)
    {
        unsigned char c = (unsigned char)*p;

        if (c == '\n')
        {
            y += 10 * scale;
            continue;
        }

        if (c >= 128)
            c = '?';

        for (int row = 0; row < 8; row++)
        {
            unsigned char bits = (unsigned char)font8x8_basic[c][row];
            for (int col = 0; col < 8; col++)
            {
                if (bits & (1 << col))
                    scene->FillRectangle(x + col * scale, y + row * scale, scale, scale, color);
            }
        }

        x += 8 * scale;
    }
}

static void drawMenu(Scene2D *scene, int selected, const char *statusMsg, bool isError)
{
    scene->FrameBufferFill(kBg);

    // Header
    drawText(scene, 100, 48, "CHEAT MANAGER", 5, kText);
    drawText(scene, 104, 108, "INSTALADOR DE CHEATS PARA GOLDHEN", 2, kMuted);
    scene->FillRectangle(100, 150, 1720, 3, kAccent);

    // Pack list
    const int itemX = 100;
    const int itemW = 1720;
    const int itemH = 120;
    const int itemGap = 20;
    const int listY = 190;

    for (int i = 0; i < kCheatPackCount; i++)
    {
        int y = listY + i * (itemH + itemGap);
        bool sel = (i == selected);
        bool installed = packInstalled(i);

        scene->FillRectangle(itemX, y, itemW, itemH, sel ? kPanelSel : kPanel);

        if (sel)
            scene->FillRectangle(itemX, y, 12, itemH, kAccent);

        drawText(scene, itemX + 40, y + 22, kCheatPacks[i].title, 4, sel ? kText : kMuted);
        drawText(scene, itemX + 42, y + 74, kCheatPacks[i].subtitle, 2, kMuted);

        const char *status = installed ? "INSTALADO" : "NAO INSTALADO";
        Color statusColor = installed ? kAccent : kMuted;
        int sw = textWidth(status, 3);
        drawText(scene, itemX + itemW - sw - 40, y + 46, status, 3, statusColor);
    }

    // Status / message line
    drawText(scene, 104, 802, statusMsg, 3, isError ? kError : kWarn);

    // Footer
    scene->FillRectangle(100, 860, 1720, 2, kPanelSel);
    drawText(scene, 104, 884, "SETAS: NAVEGAR   X: INSTALAR   QUADRADO: REMOVER   OPTIONS: SAIR", 2, kText);
    drawText(scene, 104, 924, "USE SOMENTE OFFLINE (STORY MODE). CHEATS ONLINE = BAN.", 2, kWarn);
    drawText(scene, 104, 964, "DESTINO: /data/GoldHEN/cheats/JSON OU /MC4", 2, kMuted);
    drawText(scene, 104, 1004, "CHEATS: GOLDHEN CHEAT REPOSITORY / PS4TRAINER", 2, kMuted);
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    Scene2D *scene = new Scene2D(FRAME_WIDTH, FRAME_HEIGHT, FRAME_DEPTH);
    if (!scene->Init(0xC000000, 2))
    {
        // Nothing else we can do without a framebuffer.
        for (;;)
            sceKernelUsleep(1000000);
    }

    initPad();

    int selected = 0;
    uint32_t prevButtons = 0;
    int frameID = 0;
    bool dirty = true;
    bool statusIsError = false;
    char statusMsg[256];
    snprintf(statusMsg, sizeof(statusMsg), "SELECIONE UM PACOTE E APERTE X PARA INSTALAR.");

    for (;;)
    {
        if (g_pad < 0 && (frameID % 60) == 0)
            initPad();

        uint32_t buttons = readButtons();
        uint32_t pressed = buttons & ~prevButtons;
        prevButtons = buttons;

        if (pressed & ORBIS_PAD_BUTTON_UP)
        {
            selected = (selected + kCheatPackCount - 1) % kCheatPackCount;
            dirty = true;
        }

        if (pressed & ORBIS_PAD_BUTTON_DOWN)
        {
            selected = (selected + 1) % kCheatPackCount;
            dirty = true;
        }

        if (pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            statusIsError = !installPack(selected, statusMsg, sizeof(statusMsg));
            dirty = true;
        }

        if (pressed & ORBIS_PAD_BUTTON_SQUARE)
        {
            statusIsError = false;
            removePack(selected, statusMsg, sizeof(statusMsg));
            dirty = true;
        }

        if (pressed & ORBIS_PAD_BUTTON_OPTIONS)
            break;

        if (dirty)
        {
            drawMenu(scene, selected, statusMsg, statusIsError);
            dirty = false;
        }

        scene->SubmitFlip(frameID);
        scene->FrameWait(frameID);
        scene->FrameBufferSwap();
        frameID++;
    }

    if (g_pad >= 0)
        scePadClose(g_pad);

    return 0;
}
