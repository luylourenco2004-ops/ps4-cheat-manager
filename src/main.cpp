// PS4 Manager v2.00 - homebrew suite for GoldHEN (cheats, files, PKG, network, extras)
// Builds with the OpenOrbis PS4 Toolchain.

#include "app.h"

#include <stdio.h>
#include <string.h>

#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/Rtc.h>

struct HomeItem
{
    const char *title;
    const char *desc;
    Screen target;
    Color color;
};

static const HomeItem kHomeItems[] = {
    {"CHEATS", "INSTALAR CHEATS DO GOLDHEN (RDR1 / RDR2)", Screen::Cheats, kAccent},
    {"ARQUIVOS", "NAVEGAR, COPIAR, MOVER, RENOMEAR, APAGAR E CRIAR PASTAS", Screen::Files, kCyan},
    {"INSTALAR PKG", "PKGs DO CONSOLE, DE /data/pkg OU DO PENDRIVE", Screen::Pkg, kBlue},
    {"REDE / FTP", "IP DO PS4, FTP DO GOLDHEN (2121) E SERVIDOR WEB (8080)", Screen::Network, kPurple},
    {"EXTRAS", "INFO, RELOGIO, TESTE DE CONTROLE, DVD, CORES E MAIS", Screen::Extras, kOrange},
    {"SOBRE", "CREDITOS, VERSAO E AVISOS", Screen::About, kPink},
};
static const int kHomeCount = (int)(sizeof(kHomeItems) / sizeof(kHomeItems[0]));

static void readClock(TimeTable &t)
{
    memset(&t, 0, sizeof(t));
    sceRtcGetCurrentClockLocalTime(&t);
}

static void drawHome(int sel, const TimeTable &t, const std::string &ip)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("PS4 MANAGER", "GOLDHEN HOMEBREW SUITE - V2.00  |  TITLE ID BREW00420");

    // Top-right: clock + IP
    char clockBuf[16];
    snprintf(clockBuf, sizeof(clockBuf), "%02u:%02u", t.hour, t.minute);
    drawTextRight(1820, 44, clockBuf, 4, kText);
    std::string ipLine = "IP: " + ip;
    drawTextRight(1820, 100, ipLine.c_str(), 2, ip == "SEM REDE" ? kError : kMuted);

    const int itemX = 100;
    const int itemW = 1720;
    const int itemH = 96;
    const int step = 110;
    const int listY = 170;

    for (int i = 0; i < kHomeCount; i++)
    {
        int y = listY + i * step;
        bool s = (i == sel);

        g_scene->FillRectangle(itemX, y, itemW, itemH, s ? kPanelSel : kPanel);
        g_scene->FillRectangle(itemX, y, 12, itemH, kHomeItems[i].color);

        drawText(itemX + 44, y + 12, kHomeItems[i].title, 4, s ? kText : kMuted);
        drawTextClipped(itemX + 46, y + 62, kHomeItems[i].desc, 2, kMuted, 1500);

        if (s)
            drawTextRight(itemX + itemW - 36, y + 30, ">", 4, kText);
    }

    drawFooter("SETAS: NAVEGAR   X: ABRIR   OPTIONS: SAIR",
               "CHEATS SOMENTE OFFLINE (STORY MODE). CHEAT ONLINE = BAN.",
               kWarn,
               "FTP DO GOLDHEN: PORTA 2121  |  SERVIDOR WEB DO APP: TELA REDE / FTP");
}

Screen screenHome()
{
    int sel = 0;
    bool dirty = true;
    std::string ip = getLocalIp();
    TimeTable t;
    readClock(t);
    int lastRefresh = g_frameID;

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            sel = (sel + kHomeCount - 1) % kHomeCount;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            sel = (sel + 1) % kHomeCount;
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
            return kHomeItems[sel].target;

        if (g_in.pressed & ORBIS_PAD_BUTTON_OPTIONS)
            return Screen::Exit;

        if (g_frameID - lastRefresh >= 60)
        {
            lastRefresh = g_frameID;
            TimeTable nt;
            readClock(nt);
            std::string nip = getLocalIp();
            if (nt.minute != t.minute || nip != ip)
            {
                t = nt;
                ip = nip;
                dirty = true;
            }
        }

        if (dirty)
        {
            drawHome(sel, t, ip);
            dirty = false;
        }
        presentFrame();
    }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    g_scene = new Scene2D(1920, 1080, 4);
    if (!g_scene->Init(0xC000000, 2))
    {
        // Nothing else we can do without a framebuffer.
        for (;;)
            sceKernelUsleep(1000000);
    }

    initPad();

    Screen cur = Screen::Home;
    while (cur != Screen::Exit)
    {
        switch (cur)
        {
            case Screen::Home: cur = screenHome(); break;
            case Screen::Cheats: cur = screenCheats(); break;
            case Screen::Files: cur = screenFiles(); break;
            case Screen::Pkg: cur = screenPkg(); break;
            case Screen::Network: cur = screenNetwork(); break;
            case Screen::Extras: cur = screenExtras(); break;
            case Screen::Info: cur = screenInfo(); break;
            case Screen::Clock: cur = screenClock(); break;
            case Screen::PadTest: cur = screenPadTest(); break;
            case Screen::Dvd: cur = screenDvd(); break;
            case Screen::Colors: cur = screenColors(); break;
            case Screen::Coin: cur = screenCoin(); break;
            case Screen::About: cur = screenAbout(); break;
            default: cur = Screen::Exit; break;
        }
    }

    if (g_pad >= 0)
        scePadClose(g_pad);

    return 0;
}
