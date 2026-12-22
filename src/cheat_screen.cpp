// Cheats screen: installs/removes the embedded GoldHEN cheat packs.

#include "app.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#include <orbis/Pad.h>

#include "cheats.h"

// GoldHEN looks for cheats in /data/GoldHEN/cheats/<format>/.
// Some setups expose the same location as /user/data/GoldHEN/cheats/.
static const char *kCheatBases[] = {
    "/data/GoldHEN/cheats",
    "/user/data/GoldHEN/cheats",
};
static const int kCheatBaseCount = (int)(sizeof(kCheatBases) / sizeof(kCheatBases[0]));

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
        if (pathExists(path))
            return true;
    }
    return false;
}

int countInstalledCheats()
{
    int count = 0;
    for (int i = 0; i < kCheatPackCount; i++)
    {
        if (packInstalled(i))
            count++;
    }
    return count;
}

int totalCheatPacks()
{
    return kCheatPackCount;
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
        if (pathExists(path))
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

static void drawCheatMenu(int selected, const char *statusMsg, bool isError)
{
    g_scene->FrameBufferFill(kBg);

    drawHeader("CHEATS", "INSTALADOR DE CHEATS PARA GOLDHEN - USE SOMENTE OFFLINE (STORY MODE)");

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

        g_scene->FillRectangle(itemX, y, itemW, itemH, sel ? kPanelSel : kPanel);

        if (sel)
            g_scene->FillRectangle(itemX, y, 12, itemH, kAccent);

        drawText(itemX + 40, y + 22, kCheatPacks[i].title, 4, sel ? kText : kMuted);
        drawText(itemX + 42, y + 74, kCheatPacks[i].subtitle, 2, kMuted);

        const char *status = installed ? "INSTALADO" : "NAO INSTALADO";
        Color statusColor = installed ? kAccent : kMuted;
        int sw = textWidth(status, 3);
        drawText(itemX + itemW - sw - 40, y + 46, status, 3, statusColor);
    }

    drawTextClipped(104, 802, statusMsg, 3, isError ? kError : kWarn, 1712);

    drawFooter("SETAS: NAVEGAR   X: INSTALAR   QUADRADO: REMOVER   O: VOLTAR",
               "DESTINO: /data/GoldHEN/cheats/JSON OU /MC4",
               kMuted,
               "CHEATS: GOLDHEN CHEAT REPOSITORY / PS4TRAINER - ONLINE = BAN");
}

Screen screenCheats()
{
    int selected = 0;
    bool dirty = true;
    bool statusIsError = false;
    char statusMsg[256];
    snprintf(statusMsg, sizeof(statusMsg), "SELECIONE UM PACOTE E APERTE X PARA INSTALAR.");

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            selected = (selected + kCheatPackCount - 1) % kCheatPackCount;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            selected = (selected + 1) % kCheatPackCount;
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            statusIsError = !installPack(selected, statusMsg, sizeof(statusMsg));
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_SQUARE)
        {
            statusIsError = false;
            removePack(selected, statusMsg, sizeof(statusMsg));
            dirty = true;
        }

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return Screen::Home;

        if (dirty)
        {
            drawCheatMenu(selected, statusMsg, statusIsError);
            dirty = false;
        }
        presentFrame();
    }
}
