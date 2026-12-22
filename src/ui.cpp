#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include "font8x8_basic.h"

// ---------------------------------------------------------------------------
// Palette and globals
// ---------------------------------------------------------------------------

const Color kBg       = {14, 17, 28};
const Color kPanel    = {24, 29, 46};
const Color kPanelSel = {36, 48, 80};
const Color kAccent   = {86, 220, 128};
const Color kText     = {235, 240, 250};
const Color kMuted    = {130, 142, 170};
const Color kWarn     = {255, 196, 84};
const Color kError    = {255, 110, 110};
const Color kBlue     = {86, 156, 255};
const Color kPurple   = {170, 120, 255};
const Color kPink     = {255, 110, 190};
const Color kCyan     = {80, 220, 235};
const Color kOrange   = {255, 150, 70};

Scene2D *g_scene = NULL;
int g_frameID = 0;
int g_pad = -1;
int g_userId = -1;
InputState g_in;
ProgressCallback g_progressCb = NULL;

// ---------------------------------------------------------------------------
// Controller
// ---------------------------------------------------------------------------

void initPad()
{
    if (g_pad >= 0)
        return;

    scePadInit();

    OrbisUserServiceInitializeParams param;
    memset(&param, 0, sizeof(param));
    param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&param);

    int userID = -1;
    if (sceUserServiceGetInitialUser(&userID) < 0)
        return;

    g_userId = userID;
    g_pad = scePadOpen(userID, 0, 0, NULL);
}

static uint32_t s_prevButtons = 0;
static uint32_t s_hold[4] = {0, 0, 0, 0};

void pollInput()
{
    if (g_pad < 0 && (g_frameID % 60) == 0)
        initPad();

    uint32_t buttons = 0;

    memset(&g_in, 0, sizeof(g_in));

    if (g_pad >= 0)
    {
        OrbisPadData data;
        memset(&data, 0, sizeof(data));

        if (scePadReadState(g_pad, &data) >= 0)
        {
            buttons = data.buttons;
            g_in.lx = data.leftStick.x;
            g_in.ly = data.leftStick.y;
            g_in.rx = data.rightStick.x;
            g_in.ry = data.rightStick.y;
            g_in.l2 = data.analogButtons.l2;
            g_in.r2 = data.analogButtons.r2;
            g_in.connected = true;
        }
    }

    g_in.held = buttons;
    g_in.pressed = buttons & ~s_prevButtons;
    g_in.released = ~buttons & s_prevButtons;
    s_prevButtons = buttons;

    static const uint32_t dirs[4] = {
        ORBIS_PAD_BUTTON_UP,
        ORBIS_PAD_BUTTON_DOWN,
        ORBIS_PAD_BUTTON_LEFT,
        ORBIS_PAD_BUTTON_RIGHT,
    };

    g_in.repeat = 0;
    for (int i = 0; i < 4; i++)
    {
        if (buttons & dirs[i])
        {
            s_hold[i]++;
            if (s_hold[i] == 1 || (s_hold[i] > 20 && (s_hold[i] - 20) % 5 == 0))
                g_in.repeat |= dirs[i];
        }
        else
        {
            s_hold[i] = 0;
        }
    }
}

void presentFrame()
{
    g_scene->SubmitFlip(g_frameID);
    g_scene->FrameWait(g_frameID);
    g_scene->FrameBufferSwap();
    g_frameID++;
}

// ---------------------------------------------------------------------------
// Text and basic drawing helpers
// ---------------------------------------------------------------------------

int textWidth(const char *text, int scale)
{
    return (int)strlen(text) * 8 * scale;
}

void drawText(int x, int y, const char *text, int scale, Color color)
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

        if (c >= 32)
        {
            for (int row = 0; row < 8; row++)
            {
                unsigned char bits = (unsigned char)font8x8_basic[c][row];
                for (int col = 0; col < 8; col++)
                {
                    if (bits & (1 << col))
                        g_scene->FillRectangle(x + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }

        x += 8 * scale;
    }
}

void drawTextClipped(int x, int y, const char *text, int scale, Color color, int maxWidth)
{
    int charW = 8 * scale;
    int maxChars = maxWidth / charW;
    if (maxChars <= 0)
        return;

    int len = (int)strlen(text);
    if (len <= maxChars)
    {
        drawText(x, y, text, scale, color);
        return;
    }

    if (maxChars <= 3)
    {
        char tmp[8];
        int n = maxChars < 7 ? maxChars : 7;
        memcpy(tmp, text, n);
        tmp[n] = '\0';
        drawText(x, y, tmp, scale, color);
        return;
    }

    char *tmp = (char *)malloc((size_t)maxChars + 1);
    if (!tmp)
        return;
    memcpy(tmp, text, (size_t)(maxChars - 3));
    tmp[maxChars - 3] = '.';
    tmp[maxChars - 2] = '.';
    tmp[maxChars - 1] = '.';
    tmp[maxChars] = '\0';
    drawText(x, y, tmp, scale, color);
    free(tmp);
}

void drawTextRight(int xRight, int y, const char *text, int scale, Color color)
{
    drawText(xRight - textWidth(text, scale), y, text, scale, color);
}

void drawTextCenter(int y, const char *text, int scale, Color color)
{
    drawText((1920 - textWidth(text, scale)) / 2, y, text, scale, color);
}

void drawHeader(const char *title, const char *subtitle)
{
    drawText(100, 40, title, 5, kText);
    if (subtitle)
        drawTextClipped(104, 100, subtitle, 2, kMuted, 1712);
    g_scene->FillRectangle(100, 140, 1720, 3, kAccent);
}

void drawFooter(const char *line1, const char *line2, Color line2Color, const char *line3)
{
    g_scene->FillRectangle(100, 896, 1720, 2, kPanelSel);
    drawTextClipped(104, 910, line1, 2, kText, 1712);
    if (line2)
        drawTextClipped(104, 942, line2, 2, line2Color, 1712);
    if (line3)
        drawTextClipped(104, 974, line3, 2, kMuted, 1712);
}

void drawScrollbar(int x, int y, int h, int total, int visible, int top)
{
    if (total <= visible || total <= 0)
        return;

    g_scene->FillRectangle(x, y, 10, h, kPanel);

    int thumbH = h * visible / total;
    if (thumbH < 40)
        thumbH = 40;

    int maxTop = total - visible;
    int thumbY = y + (h - thumbH) * top / maxTop;
    g_scene->FillRectangle(x, thumbY, 10, thumbH, kMuted);
}

void formatSize(uint64_t bytes, char *out, size_t outSize)
{
    if (bytes < 1024ULL)
    {
        snprintf(out, outSize, "%llu B", (unsigned long long)bytes);
    }
    else if (bytes < 1024ULL * 1024ULL)
    {
        uint64_t v = bytes * 10ULL / 1024ULL;
        snprintf(out, outSize, "%llu.%llu KB", (unsigned long long)(v / 10), (unsigned long long)(v % 10));
    }
    else if (bytes < 1024ULL * 1024ULL * 1024ULL)
    {
        uint64_t v = bytes * 10ULL / (1024ULL * 1024ULL);
        snprintf(out, outSize, "%llu.%llu MB", (unsigned long long)(v / 10), (unsigned long long)(v % 10));
    }
    else
    {
        uint64_t v = bytes * 100ULL / (1024ULL * 1024ULL * 1024ULL);
        snprintf(out, outSize, "%llu.%02llu GB", (unsigned long long)(v / 100), (unsigned long long)(v % 100));
    }
}

bool endsWithCI(const std::string &s, const char *suffix)
{
    size_t sl = strlen(suffix);
    if (s.size() < sl)
        return false;

    size_t off = s.size() - sl;
    for (size_t i = 0; i < sl; i++)
    {
        if (tolower((unsigned char)s[off + i]) != tolower((unsigned char)suffix[i]))
            return false;
    }
    return true;
}

bool startsWith(const std::string &s, const char *prefix)
{
    size_t pl = strlen(prefix);
    return s.size() >= pl && s.compare(0, pl, prefix) == 0;
}

// ---------------------------------------------------------------------------
// Modal message box / confirmation
// ---------------------------------------------------------------------------

void drawMessageBox(const char *title, const std::vector<std::string> &lines, const char *hint)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader(title, NULL);

    int boxY = 200;
    int boxH = 600;
    g_scene->FillRectangle(160, boxY, 1600, boxH, kPanel);
    g_scene->FillRectangle(160, boxY, 1600, 4, kAccent);

    int y = boxY + 50;
    for (size_t i = 0; i < lines.size() && y < boxY + boxH - 60; i++)
    {
        drawTextClipped(210, y, lines[i].c_str(), 3, kText, 1500);
        y += 46;
    }

    if (hint)
        drawTextCenter(830, hint, 2, kWarn);
}

void showMessage(const char *title, const std::vector<std::string> &lines, const char *hint)
{
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CROSS | ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE |
                            ORBIS_PAD_BUTTON_SQUARE | ORBIS_PAD_BUTTON_OPTIONS))
            break;

        if (dirty)
        {
            drawMessageBox(title, lines, hint);
            dirty = false;
        }
        presentFrame();
    }
}

bool confirmDialog(const char *question, const char *detail)
{
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
            return true;
        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return false;

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader("CONFIRMAR", NULL);

            g_scene->FillRectangle(260, 280, 1400, 380, kPanel);
            g_scene->FillRectangle(260, 280, 1400, 4, kWarn);

            drawTextCenter(340, question, 5, kText);
            if (detail)
            {
                // detail may contain newlines: draw line by line
                const char *p = detail;
                int y = 440;
                while (*p && y < 600)
                {
                    const char *nl = strchr(p, '\n');
                    char line[512];
                    size_t len = nl ? (size_t)(nl - p) : strlen(p);
                    if (len >= sizeof(line))
                        len = sizeof(line) - 1;
                    memcpy(line, p, len);
                    line[len] = '\0';
                    drawTextClipped(320, y, line, 3, kMuted, 1280);
                    y += 42;
                    if (!nl)
                        break;
                    p = nl + 1;
                }
            }

            drawTextCenter(720, "X: SIM      O: NAO", 4, kWarn);
            dirty = false;
        }
        presentFrame();
    }
}

// ---------------------------------------------------------------------------
// On-screen keyboard (works with the controller, no system dialog needed)
// ---------------------------------------------------------------------------

static const char *kKbRows[9] = {
    "ABCDEFGHIJ",
    "KLMNOPQRST",
    "UVWXYZ0123",
    "abcdefghij",
    "klmnopqrst",
    "uvwxyz._-~",
    "456789()[]",
    "{}+=@#$%&!",
    "?,;:'\"/\\* ",
};

bool runKeyboard(const char *title, const char *hint, std::string &text, size_t maxLen)
{
    int curRow = 0;
    int curCol = 0;
    bool dirty = true;

    const int cols = 10;
    const int rows = 9;
    const int cellW = 140;
    const int cellH = 54;
    const int gapX = 8;
    const int gapY = 8;
    const int gridW = cols * cellW + (cols - 1) * gapX;
    const int gridX = (1920 - gridW) / 2;
    const int gridY = 280;

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            curRow = (curRow + rows - 1) % rows;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            curRow = (curRow + 1) % rows;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_LEFT)
        {
            curCol = (curCol + cols - 1) % cols;
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_RIGHT)
        {
            curCol = (curCol + 1) % cols;
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (text.size() < maxLen)
            {
                text.push_back(kKbRows[curRow][curCol]);
                dirty = true;
            }
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_SQUARE)
        {
            if (!text.empty())
            {
                text.erase(text.size() - 1);
                dirty = true;
            }
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_L2)
        {
            text.clear();
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_TRIANGLE)
            return true;

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return false;

        if (dirty)
        {
            g_scene->FrameBufferFill(kBg);
            drawHeader(title, hint);

            // Text box
            g_scene->FillRectangle(160, 170, 1600, 70, kPanel);
            g_scene->FillRectangle(160, 170, 8, 70, kAccent);

            std::string shown = text;
            size_t maxShown = 64;
            if (shown.size() > maxShown)
                shown = shown.substr(shown.size() - maxShown);

            drawTextClipped(190, 192, shown.c_str(), 3, kText, 1480);
            int cursorX = 190 + textWidth(shown.c_str(), 3);
            g_scene->FillRectangle(cursorX + 2, 190, 4, 28, kAccent);

            // Character grid
            for (int r = 0; r < rows; r++)
            {
                for (int c = 0; c < cols; c++)
                {
                    int x = gridX + c * (cellW + gapX);
                    int y = gridY + r * (cellH + gapY);
                    bool sel = (r == curRow && c == curCol);

                    g_scene->FillRectangle(x, y, cellW, cellH, sel ? kAccent : kPanel);

                    char ch = kKbRows[r][c];
                    char label[8];
                    if (ch == ' ')
                        snprintf(label, sizeof(label), "ESP");
                    else
                        snprintf(label, sizeof(label), "%c", ch);

                    Color tc = sel ? kBg : kText;
                    int lw = textWidth(label, 3);
                    drawText(x + (cellW - lw) / 2, y + (cellH - 24) / 2, label, 3, tc);
                }
            }

            drawFooter("X: ESCOLHER   QUADRADO: APAGAR   TRIANGULO: CONFIRMAR   O: CANCELAR",
                       "L2: LIMPAR TUDO   |   ESP = ESPACO",
                       kMuted);
            dirty = false;
        }
        presentFrame();
    }
}
