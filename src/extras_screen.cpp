// Extras: system info, clock, controller test, DVD, color test, notification,
// coin flip and about screen.

#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <orbis/Pad.h>
#include <orbis/Rtc.h>
#include <orbis/libkernel.h>
#include <orbis/UserService.h>

static const float kPi = 3.14159265358979f;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static void readRtc(TimeTable &t)
{
    memset(&t, 0, sizeof(t));
    sceRtcGetCurrentClockLocalTime(&t);
}

static int dayOfWeek(int y, int m, int d)
{
    static const int table[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3)
        y -= 1;
    int w = (y + y / 4 - y / 100 + y / 400 + table[m - 1] + d) % 7;
    if (w < 0)
        w += 7;
    return w; // 0 = domingo
}

static void drawThickLine(int x0, int y0, int x1, int y1, int thickness, Color c)
{
    if (thickness < 1)
        thickness = 1;
    int half = thickness / 2;
    for (int ox = -half; ox <= half; ox++)
    {
        for (int oy = -half; oy <= half; oy++)
            g_scene->DrawLine(x0 + ox, y0 + oy, x1 + ox, y1 + oy, c);
    }
}

// ---------------------------------------------------------------------------
// Extras menu
// ---------------------------------------------------------------------------

struct ExtraItem
{
    const char *title;
    const char *desc;
    Screen target;
    Color color;
    bool notify;
};

static void drawExtrasMenu(int sel, const char *status, bool isErr)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("EXTRAS", "UTILIDADES E PASSATEMPOS DO PS4 MANAGER");

    static const ExtraItem items[] = {
        {"INFO DO SISTEMA", "FIRMWARE, USUARIO, IP, ESPACO LIVRE E CHEATS", Screen::Info, kCyan, false},
        {"RELOGIO", "HORA, DATA E RELOGIO ANALOGICO", Screen::Clock, kAccent, false},
        {"TESTE DE CONTROLE", "BOTOES, ANALOGICOS, LUZ DO CONTROLE E VIBRACAO", Screen::PadTest, kOrange, false},
        {"DVD QUICANDO", "PASSA-TEMPO INUTIL (MAS BONITO)", Screen::Dvd, kPink, false},
        {"TESTE DE CORES", "VERMELHO, VERDE, AZUL, CINZA E BARRAS - BOM PRA TESTAR A TV", Screen::Colors, kBlue, false},
        {"NOTIFICACAO TESTE", "MANDA UM AVISO DO PS4 NA TELA", Screen::Extras, kWarn, true},
        {"CARA OU COROA", "SORTEIO INUTIL PRA DECIDIR QUALQUER COISA", Screen::Coin, kPurple, false},
        {"FECHAR APP", "SAI DO PS4 MANAGER", Screen::Exit, kError, false},
    };
    const int count = (int)(sizeof(items) / sizeof(items[0]));

    const int rowH = 74;
    const int step = 82;
    const int listY = 164;

    for (int i = 0; i < count; i++)
    {
        int y = listY + i * step;
        bool s = (i == sel);

        g_scene->FillRectangle(100, y, 1720, rowH, s ? kPanelSel : kPanel);
        g_scene->FillRectangle(100, y, 12, rowH, items[i].color);

        drawText(140, y + 8, items[i].title, 3, s ? kText : kMuted);
        drawTextClipped(142, y + 42, items[i].desc, 2, kMuted, 1400);

        if (s)
            drawTextRight(1790, y + 22, ">", 3, kText);
    }

    if (status && status[0])
        drawTextClipped(104, 850, status, 2, isErr ? kError : kAccent, 1712);

    drawFooter("SETAS: NAVEGAR   X: ABRIR   O: VOLTAR",
               "TUDO AQUI RODA 100% NO PS4, SEM INTERNET E SEM MODIFICAR NADA DO SISTEMA.",
               kMuted);
}

Screen screenExtras()
{
    static const Screen targets[] = {
        Screen::Info, Screen::Clock, Screen::PadTest, Screen::Dvd,
        Screen::Colors, Screen::Extras, Screen::Coin, Screen::Exit,
    };
    static const int notifyIndex = 5;
    const int count = 8;

    int sel = 0;
    bool dirty = true;
    std::string status;
    bool statusErr = false;

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            sel = (sel + count - 1) % count;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            sel = (sel + 1) % count;
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (sel == notifyIndex)
            {
                OrbisNotificationRequest req;
                memset(&req, 0, sizeof(req));
                req.type = NotificationRequest;
                req.useIconImageUri = 0;
                snprintf(req.message, sizeof(req.message), "PS4 MANAGER: TESTE DE NOTIFICACAO!");
                int rc = sceKernelSendNotificationRequest(0, &req, sizeof(req), 0);
                if (rc == 0)
                {
                    status = "NOTIFICACAO ENVIADA! OLHE NO CANTO SUPERIOR ESQUERDO DA TELA.";
                    statusErr = false;
                }
                else
                {
                    char buf[128];
                    snprintf(buf, sizeof(buf), "FALHA AO ENVIAR NOTIFICACAO (0x%08X).", (unsigned int)rc);
                    status = buf;
                    statusErr = true;
                }
            }
            else
            {
                return targets[sel];
            }
            dirty = true;
        }

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return Screen::Home;

        if (dirty)
        {
            drawExtrasMenu(sel, status.c_str(), statusErr);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// System info
// ---------------------------------------------------------------------------

static std::string trimCopy(const char *s)
{
    std::string out = s;
    size_t a = 0;
    while (a < out.size() && (out[a] == ' ' || out[a] == '\t'))
        a++;
    size_t b = out.size();
    while (b > a && (out[b - 1] == ' ' || out[b - 1] == '\t'))
        b--;
    return out.substr(a, b - a);
}

static void buildInfoLines(std::vector<std::string> &lines)
{
    lines.clear();
    char buf[512];

    OrbisKernelSwVersion ver;
    memset(&ver, 0, sizeof(ver));
    ver.Size = sizeof(ver);
    if (sceKernelGetSystemSwVersion(&ver) == 0)
    {
        std::string v = trimCopy(ver.VersionString);
        snprintf(buf, sizeof(buf), "FIRMWARE: %s", v.empty() ? "?" : v.c_str());
    }
    else
    {
        snprintf(buf, sizeof(buf), "FIRMWARE: (ERRO AO LER)");
    }
    lines.push_back(buf);

    char userName[64];
    memset(userName, 0, sizeof(userName));
    if (g_userId >= 0 && sceUserServiceGetUserName(g_userId, userName, sizeof(userName)) == 0)
        snprintf(buf, sizeof(buf), "USUARIO: %s", userName);
    else
        snprintf(buf, sizeof(buf), "USUARIO: (DESCONHECIDO)");
    lines.push_back(buf);

    std::string ip = getLocalIp();
    lines.push_back("IP LOCAL: " + ip + (ip == "SEM REDE" ? "" : "   (FTP GOLDHEN: PORTA 2121)"));

    TimeTable t;
    readRtc(t);
    static const char *wdays[] = {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SAB"};
    int wd = dayOfWeek(t.year, t.month, t.day);
    snprintf(buf, sizeof(buf), "DATA/HORA: %02u/%02u/%04u %02u:%02u:%02u (%s)", t.day, t.month, t.year,
             t.hour, t.minute, t.second, wdays[wd]);
    lines.push_back(buf);

    uint64_t total = 0, freeB = 0;
    char a[32], b[32];
    if (getFreeSpace("/data", total, freeB))
    {
        formatSize(freeB, a, sizeof(a));
        formatSize(total, b, sizeof(b));
        snprintf(buf, sizeof(buf), "ESPACO /data: %s LIVRES DE %s", a, b);
        lines.push_back(buf);
    }
    else
    {
        lines.push_back("ESPACO /data: (ERRO AO LER)");
    }

    if (getFreeSpace("/user", total, freeB))
    {
        formatSize(freeB, a, sizeof(a));
        formatSize(total, b, sizeof(b));
        snprintf(buf, sizeof(buf), "ESPACO /user: %s LIVRES DE %s", a, b);
        lines.push_back(buf);
    }
    else
    {
        lines.push_back("ESPACO /user: (ERRO AO LER)");
    }

    if (pathExists("/data/GoldHEN"))
        lines.push_back("GOLDHEN: PASTAS ENCONTRADAS EM /data/GoldHEN");
    else
        lines.push_back("GOLDHEN: NAO ENCONTRADO - RODE O GOLDHEN ANTES DE USAR CHEATS");

    snprintf(buf, sizeof(buf), "CHEATS INSTALADOS: %d DE %d PACOTES", countInstalledCheats(), totalCheatPacks());
    lines.push_back(buf);

    lines.push_back("APP: PS4 MANAGER V2.00 - TITLE ID BREW00420");
    lines.push_back("CHEATS SOMENTE OFFLINE (STORY MODE). ONLINE = BAN.");
}

Screen screenInfo()
{
    std::vector<std::string> lines;
    buildInfoLines(lines);
    bool dirty = true;
    int lastFrame = g_frameID;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS | ORBIS_PAD_BUTTON_CROSS))
            return Screen::Extras;

        if (g_frameID - lastFrame >= 60)
        {
            buildInfoLines(lines);
            lastFrame = g_frameID;
            dirty = true;
        }

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("INFO DO SISTEMA", "DADOS DO PS4, DA REDE E DO GOLDHEN");

            g_scene->FillRectangle(100, 170, 1720, 690, kPanel);
            g_scene->FillRectangle(100, 170, 1720, 4, kCyan);

            int y = 206;
            for (size_t i = 0; i < lines.size(); i++)
            {
                drawTextClipped(140, y, lines[i].c_str(), 3, i == lines.size() - 1 ? kWarn : kText, 1640);
                y += 56;
            }

            drawFooter("O OU X: VOLTAR", "ATUALIZA SOZINHO A CADA 1 SEGUNDO", kMuted);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// Clock
// ---------------------------------------------------------------------------

Screen screenClock()
{
    bool dirty = true;
    int lastSecond = -1;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS | ORBIS_PAD_BUTTON_CROSS))
            return Screen::Extras;

        TimeTable t;
        readRtc(t);

        if ((int)t.second != lastSecond)
        {
            lastSecond = (int)t.second;
            dirty = true;
        }

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("RELOGIO", "HORA LOCAL DO PS4");

            char buf[64];
            snprintf(buf, sizeof(buf), "%02u:%02u:%02u", t.hour, t.minute, t.second);
            drawTextCenter(160, buf, 10, kAccent);

            int cx = 960;
            int cy = 500;
            int r = 200;

            g_scene->DrawCircle(cx, cy, r, 6, kText);
            g_scene->DrawCircle(cx, cy, r - 18, 2, kPanelSel);

            for (int i = 0; i < 12; i++)
            {
                float a = (float)i * kPi / 6.0f;
                int x1 = cx + (int)((r - 14) * sinf(a));
                int y1 = cy - (int)((r - 14) * cosf(a));
                int x2 = cx + (int)((r - (i % 3 == 0 ? 46 : 30)) * sinf(a));
                int y2 = cy - (int)((r - (i % 3 == 0 ? 46 : 30)) * cosf(a));
                drawThickLine(x1, y1, x2, y2, i % 3 == 0 ? 6 : 3, i % 3 == 0 ? kText : kMuted);
            }

            float hourAng = ((float)(t.hour % 12) + (float)t.minute / 60.0f + (float)t.second / 3600.0f) * kPi / 6.0f;
            float minAng = ((float)t.minute + (float)t.second / 60.0f) * kPi / 30.0f;
            float secAng = (float)t.second * kPi / 30.0f;

            int hx = cx + (int)(r * 0.48f * sinf(hourAng));
            int hy = cy - (int)(r * 0.48f * cosf(hourAng));
            int mx = cx + (int)(r * 0.72f * sinf(minAng));
            int my = cy - (int)(r * 0.72f * cosf(minAng));
            int sx = cx + (int)(r * 0.84f * sinf(secAng));
            int sy = cy - (int)(r * 0.84f * cosf(secAng));

            drawThickLine(cx, cy, hx, hy, 10, kText);
            drawThickLine(cx, cy, mx, my, 6, kCyan);
            drawThickLine(cx, cy, sx, sy, 3, kError);
            g_scene->FillRectangle(cx - 10, cy - 10, 20, 20, kAccent);

            static const char *wdays[] = {"DOMINGO", "SEGUNDA-FEIRA", "TERCA-FEIRA", "QUARTA-FEIRA",
                                          "QUINTA-FEIRA", "SEXTA-FEIRA", "SABADO"};
            int wd = dayOfWeek(t.year, t.month, t.day);
            snprintf(buf, sizeof(buf), "%s, %02u/%02u/%04u", wdays[wd], t.day, t.month, t.year);
            drawTextCenter(760, buf, 4, kText);

            drawFooter("O OU X: VOLTAR", "O RELOGIO USA A HORA E O FUSO HORARIO CONFIGURADOS NO PS4.", kMuted);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// Controller test
// ---------------------------------------------------------------------------

struct ButtonLabel
{
    const char *name;
    uint32_t bit;
};

Screen screenPadTest()
{
    static const ButtonLabel buttons[] = {
        {"CIMA", ORBIS_PAD_BUTTON_UP},
        {"BAIXO", ORBIS_PAD_BUTTON_DOWN},
        {"ESQUERDA", ORBIS_PAD_BUTTON_LEFT},
        {"DIREITA", ORBIS_PAD_BUTTON_RIGHT},
        {"X", ORBIS_PAD_BUTTON_CROSS},
        {"O", ORBIS_PAD_BUTTON_CIRCLE},
        {"QUADRADO", ORBIS_PAD_BUTTON_SQUARE},
        {"TRIANGULO", ORBIS_PAD_BUTTON_TRIANGLE},
        {"L1", ORBIS_PAD_BUTTON_L1},
        {"R1", ORBIS_PAD_BUTTON_R1},
        {"L2", ORBIS_PAD_BUTTON_L2},
        {"R2", ORBIS_PAD_BUTTON_R2},
        {"L3", ORBIS_PAD_BUTTON_L3},
        {"R3", ORBIS_PAD_BUTTON_R3},
        {"OPTIONS", ORBIS_PAD_BUTTON_OPTIONS},
        {"TOUCH PAD", ORBIS_PAD_BUTTON_TOUCH_PAD},
    };
    const int btnCount = (int)(sizeof(buttons) / sizeof(buttons[0]));

    int vibeFrames = 0;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
        {
            if (g_pad >= 0)
            {
                OrbisPadVibeParam vp;
                vp.lgMotor = 0;
                vp.smMotor = 0;
                scePadSetVibration(g_pad, &vp);
                scePadResetLightBar(g_pad);
            }
            return Screen::Extras;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_SQUARE)
            vibeFrames = 25;

        if (g_pad >= 0)
        {
            if (vibeFrames > 0)
            {
                OrbisPadVibeParam vp;
                vp.lgMotor = 200;
                vp.smMotor = 180;
                scePadSetVibration(g_pad, &vp);
                vibeFrames--;
            }
            else
            {
                OrbisPadVibeParam vp;
                vp.lgMotor = 0;
                vp.smMotor = 0;
                scePadSetVibration(g_pad, &vp);
            }

            OrbisPadColor col;
            col.r = (uint8_t)g_in.lx;
            col.g = (uint8_t)g_in.ly;
            col.b = (uint8_t)g_in.rx;
            col.a = 255;
            scePadSetLightBar(g_pad, &col);
        }

        g_scene->FrameBufferFill(kBg);
        drawHeader("TESTE DE CONTROLE", "APERTE OS BOTOES E MOVA OS ANALOGICOS - A LUZ DO CONTROLE MUDA COM OS STICKS");

        // Buttons grid (4 columns x 4 rows)
        int gx = 100, gy = 180;
        int cellW = 195, cellH = 64, gap = 10;
        for (int i = 0; i < btnCount; i++)
        {
            int col = i % 4;
            int row = i / 4;
            int x = gx + col * (cellW + gap);
            int y = gy + row * (cellH + gap);

            bool down = (g_in.held & buttons[i].bit) != 0;
            if (buttons[i].bit == ORBIS_PAD_BUTTON_L2 && g_in.l2 > 80)
                down = true;
            if (buttons[i].bit == ORBIS_PAD_BUTTON_R2 && g_in.r2 > 80)
                down = true;

            g_scene->FillRectangle(x, y, cellW, cellH, down ? kAccent : kPanel);
            Color tc = down ? kBg : kMuted;
            int tw = textWidth(buttons[i].name, 2);
            drawText(x + (cellW - tw) / 2, y + (cellH - 16) / 2, buttons[i].name, 2, tc);
        }

        // Triggers
        int ty = 500;
        drawText(100, ty, "L2", 3, kText);
        g_scene->FillRectangle(180, ty + 4, 720, 24, kPanel);
        g_scene->FillRectangle(180, ty + 4, 720 * (int)g_in.l2 / 255, 24, kAccent);

        drawText(100, ty + 56, "R2", 3, kText);
        g_scene->FillRectangle(180, ty + 60, 720, 24, kPanel);
        g_scene->FillRectangle(180, ty + 60, 720 * (int)g_in.r2 / 255, 24, kOrange);

        // Status
        char buf[160];
        drawText(100, 610, g_in.connected ? "CONTROLE CONECTADO" : "CONTROLE DESCONECTADO - VERIFIQUE A CONEXAO",
                 3, g_in.connected ? kAccent : kError);
        snprintf(buf, sizeof(buf), "ANALOGICO ESQ: X=%d Y=%d   |   ANALOGICO DIR: X=%d Y=%d", g_in.lx, g_in.ly, g_in.rx, g_in.ry);
        drawTextClipped(100, 662, buf, 2, kMuted, 900);

        // Sticks
        int boxW = 340, boxH = 300;
        int lx0 = 1040, ly0 = 190;
        int rx0 = 1460, ry0 = 190;

        g_scene->FillRectangle(lx0, ly0, boxW, boxH, kPanel);
        g_scene->FillRectangle(lx0, ly0 + boxH / 2, boxW, 2, kPanelSel);
        g_scene->FillRectangle(lx0 + boxW / 2, ly0, 2, boxH, kPanelSel);
        int dotLx = lx0 + 24 + g_in.lx * (boxW - 48) / 255 - 12;
        int dotLy = ly0 + 24 + g_in.ly * (boxH - 48) / 255 - 12;
        g_scene->FillRectangle(dotLx, dotLy, 24, 24, kAccent);
        drawText(lx0, ly0 + boxH + 12, "ANALOGICO ESQUERDO", 2, kMuted);

        g_scene->FillRectangle(rx0, ry0, boxW, boxH, kPanel);
        g_scene->FillRectangle(rx0, ry0 + boxH / 2, boxW, 2, kPanelSel);
        g_scene->FillRectangle(rx0 + boxW / 2, ry0, 2, boxH, kPanelSel);
        int dotRx = rx0 + 24 + g_in.rx * (boxW - 48) / 255 - 12;
        int dotRy = ry0 + 24 + g_in.ry * (boxH - 48) / 255 - 12;
        g_scene->FillRectangle(dotRx, dotRy, 24, 24, kOrange);
        drawText(rx0, ry0 + boxH + 12, "ANALOGICO DIREITO", 2, kMuted);

        // Lightbar preview
        Color lb;
        lb.r = (uint8_t)g_in.lx;
        lb.g = (uint8_t)g_in.ly;
        lb.b = (uint8_t)g_in.rx;
        g_scene->FillRectangle(1040, 560, 760, 60, lb);
        drawText(1040, 634, "COR ATUAL DA LUZ DO CONTROLE", 2, kMuted);

        drawTextClipped(100, 846, vibeFrames > 0 ? "VIBRANDO..." : "QUADRADO: TESTAR VIBRACAO", 2, kWarn, 900);

        drawFooter("O: VOLTAR", "QUADRADO: VIBRAR   |   MEXA OS ANALOGICOS PARA MUDAR A COR DA LUZ DO CONTROLE", kMuted);

        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// DVD bouncing logo
// ---------------------------------------------------------------------------

static Color hsvToRgb(int h)
{
    h = ((h % 360) + 360) % 360;
    int sector = h / 60;
    int f = h % 60;
    int q = 255 - (255 * f) / 60;
    int t = (255 * f) / 60;
    switch (sector)
    {
        case 0: { Color c = {255, (uint8_t)t, 0}; return c; }
        case 1: { Color c = {(uint8_t)q, 255, 0}; return c; }
        case 2: { Color c = {0, 255, (uint8_t)t}; return c; }
        case 3: { Color c = {0, (uint8_t)q, 255}; return c; }
        case 4: { Color c = {(uint8_t)t, 0, 255}; return c; }
        default: { Color c = {255, 0, (uint8_t)q}; return c; }
    }
}

Screen screenDvd()
{
    const int boxW = 440;
    const int boxH = 210;
    const int minX = 100, maxX = 1820 - boxW;
    const int minY = 170, maxY = 860 - boxH;

    float x = 300.0f, y = 260.0f;
    float vx = 6.3f, vy = 4.7f;
    int hue = 140;
    int frames = 0;
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS | ORBIS_PAD_BUTTON_CROSS))
            return Screen::Extras;

        x += vx;
        y += vy;

        bool bounced = false;
        if (x <= minX) { x = (float)minX; vx = -vx; bounced = true; }
        if (x >= maxX) { x = (float)maxX; vx = -vx; bounced = true; }
        if (y <= minY) { y = (float)minY; vy = -vy; bounced = true; }
        if (y >= maxY) { y = (float)maxY; vy = -vy; bounced = true; }

        if (bounced)
        {
            hue = (hue + 67) % 360;
            dirty = true;
        }

        frames++;
        if ((frames % 4) == 0)
            dirty = true;

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("DVD QUICANDO", "PASSA-TEMPO INUTIL - APERTE O PARA VOLTAR");

            Color c = hsvToRgb(hue);
            int bx = (int)x;
            int by = (int)y;
            g_scene->FillRectangle(bx, by, boxW, boxH, c);
            g_scene->FillRectangle(bx + 10, by + 10, boxW - 20, boxH - 20, kBg);
            g_scene->FillRectangle(bx + 14, by + 14, boxW - 28, boxH - 28, c);

            int tw = textWidth("DVD", 10);
            drawText(bx + (boxW - tw) / 2, by + (boxH - 80) / 2, "DVD", 10, kBg);

            drawTextCenter(862, "QUICANDO PELAS PAREDES...", 2, kMuted);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// Color test
// ---------------------------------------------------------------------------

Screen screenColors()
{
    static const char *names[] = {"VERMELHO", "VERDE", "AZUL", "BRANCO", "PRETO", "CINZA", "BARRAS DE COR"};
    static const Color fills[] = {
        {255, 40, 40},
        {40, 220, 80},
        {60, 110, 255},
        {255, 255, 255},
        {0, 0, 0},
        {128, 128, 128},
    };
    const int modeCount = 7;
    int mode = 0;
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            mode = (mode + 1) % modeCount;
            dirty = true;
        }
        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return Screen::Extras;

        if (dirty)
        {
            if (mode < 6)
            {
                Color bg = fills[mode];
                g_scene->FrameBufferFill(bg);

                Color fg = (mode == 3) ? kBg : kText;
                if (mode == 4)
                    fg = kMuted;
                if (mode == 5)
                    fg = kBg;

                char label[128];
                snprintf(label, sizeof(label), "TESTE DE COR: %s", names[mode]);
                drawTextCenter(930, label, 3, fg);
                drawTextCenter(976, "X: PROXIMA COR   O: VOLTAR", 2, fg);
            }
            else
            {
                static const Color bars[] = {
                    {255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
                    {255, 0, 255}, {255, 0, 0}, {0, 0, 255}, {20, 20, 20},
                };
                int bw = 1920 / 8;
                for (int i = 0; i < 8; i++)
                    g_scene->FillRectangle(i * bw, 0, bw, 1080, bars[i]);

                g_scene->FillRectangle(0, 920, 1920, 160, kBg);
                drawTextCenter(940, "BARRAS DE COR", 3, kText);
                drawTextCenter(982, "X: PROXIMA COR   O: VOLTAR", 2, kMuted);
            }
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// Coin flip
// ---------------------------------------------------------------------------

Screen screenCoin()
{
    int result = 0; // 0 = cara, 1 = coroa
    int flipping = 0;
    int anim = 0;
    bool hasResult = false;
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (!flipping)
            {
                flipping = 1;
                anim = 0;
                result = (int)((g_frameID * 7919 + 13) % 2);
                hasResult = false;
            }
            dirty = true;
        }

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return Screen::Extras;

        if (flipping)
        {
            anim++;
            if (anim >= 36)
            {
                flipping = 0;
                hasResult = true;
            }
            dirty = true;
        }

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("CARA OU COROA", "SORTEIO INUTIL PRA DECIDIR QUALQUER COISA");

            int cx = 960, cy = 480, r = 230;
            bool showCara = true;
            if (flipping)
                showCara = ((anim / 4) % 2) == 0;
            else if (hasResult)
                showCara = (result == 0);

            Color face = flipping ? ((anim / 4) % 2 == 0 ? kOrange : kBlue) : (showCara ? kOrange : kBlue);

            g_scene->DrawCircle(cx, cy, r, 10, face);
            g_scene->DrawCircle(cx, cy, r - 26, 4, kPanelSel);

            const char *label = flipping ? "..." : (showCara ? "CARA" : "COROA");
            if (flipping && ((anim / 3) % 2) == 0)
                label = showCara ? "CARA" : "COROA";
            drawTextCenter(cy - 50, label, 10, kText);

            if (flipping)
                drawTextCenter(790, "GIRANDO...", 3, kWarn);
            else if (hasResult)
                drawTextCenter(790, showCara ? "DEU CARA!" : "DEU COROA!", 4, kAccent);
            else
                drawTextCenter(790, "APERTE X PARA JOGAR A MOEDA", 3, kWarn);

            drawFooter("X: JOGAR   O: VOLTAR", "RESULTADO 100% ALEATORIO (BASEDO NO RELOGIO DO CONSOLE)", kMuted);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// About
// ---------------------------------------------------------------------------

Screen screenAbout()
{
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS | ORBIS_PAD_BUTTON_CROSS))
            return Screen::Home;

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("SOBRE", "PS4 MANAGER V2.00 - GOLDHEN HOMEBREW SUITE");

            g_scene->FillRectangle(100, 170, 1720, 690, kPanel);
            g_scene->FillRectangle(100, 170, 1720, 4, kAccent);

            const char *lines[] = {
                "PS4 MANAGER V2.00 (TITLE ID BREW00420)",
                "UM APP SO PARA PS4 HOMEBREW COM GOLDHEN:",
                "- CHEATS: INSTALA PACOTES PRONTOS DO GOLDHEN (JSON / MC4)",
                "- ARQUIVOS: NAVEGA, COPIA, MOVE, RENOMEIA, APAGA E CRIA PASTAS",
                "- PKG: ENCONTRA E INSTALA PKGs DO CONSOLE OU PENDRIVE",
                "- REDE: FTP DO GOLDHEN (2121) + SERVIDOR WEB DE UPLOAD (8080)",
                "- EXTRAS: INFO, RELOGIO, TESTE DE CONTROLE, DVD, CORES E MAIS",
                "",
                "CREDITOS:",
                "OPENORBIS PS4 TOOLCHAIN | GOLDHEN E GOLDHEN CHEAT REPOSITORY",
                "AUTORES DOS CHEATS: LMN, MASSTER_S9 E COMUNIDADE PS4TRAINER",
                "FONTE BITMAP 8X8: DANIEL HEPPER (DOMINIO PUBLICO)",
                "",
                "AVISO: CHEATS SOMENTE OFFLINE (STORY MODE). ONLINE = BAN.",
                "ESTE APP NAO MODIFICA O SISTEMA DO PS4.",
                "",
                "GITHUB: github.com/luylourenco2004-ops/ps4-cheat-manager",
            };
            const int lineCount = (int)(sizeof(lines) / sizeof(lines[0]));

            int y = 200;
            for (int i = 0; i < lineCount; i++)
            {
                Color c = kText;
                if (strlen(lines[i]) == 0)
                {
                    y += 16;
                    continue;
                }
                if (lines[i][0] == '-')
                    c = kText;
                else if (startsWith(lines[i], "AVISO") || startsWith(lines[i], "CREDITOS"))
                    c = kWarn;
                else
                    c = kAccent;
                drawTextClipped(140, y, lines[i], 2, c, 1640);
                y += 28;
            }

            drawFooter("O OU X: VOLTAR", "OBRIGADO POR USAR! BOM JOGO E BONS CHEATS (OFFLINE!).", kMuted);
            dirty = false;
        }
        presentFrame();
    }
}
