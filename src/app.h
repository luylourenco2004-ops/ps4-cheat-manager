#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

#include "graphics.h"

// Shared palette (defined in ui.cpp).
extern const Color kBg;
extern const Color kPanel;
extern const Color kPanelSel;
extern const Color kAccent;
extern const Color kText;
extern const Color kMuted;
extern const Color kWarn;
extern const Color kError;
extern const Color kBlue;
extern const Color kPurple;
extern const Color kPink;
extern const Color kCyan;
extern const Color kOrange;

// Global app state (defined in ui.cpp).
extern Scene2D *g_scene;
extern int g_frameID;
extern int g_pad;
extern int g_userId;

struct InputState
{
    uint32_t held;
    uint32_t pressed;
    uint32_t released;
    uint32_t repeat; // edge + auto-repeat for the d-pad
    int lx, ly, rx, ry;
    uint8_t l2, r2;
    bool connected;
};
extern InputState g_in;

void initPad();
void pollInput();
void presentFrame();

// Progress overlay used by long file operations.
typedef void (*ProgressCallback)(const char *name, uint64_t done, uint64_t total);
extern ProgressCallback g_progressCb;

// ---------------------------------------------------------------------------
// UI helpers
// ---------------------------------------------------------------------------

int textWidth(const char *text, int scale);
void drawText(int x, int y, const char *text, int scale, Color c);
void drawTextClipped(int x, int y, const char *text, int scale, Color c, int maxWidth);
void drawTextRight(int xRight, int y, const char *text, int scale, Color c);
void drawTextCenter(int y, const char *text, int scale, Color c);
void drawHeader(const char *title, const char *subtitle);
void drawFooter(const char *line1, const char *line2, Color line2Color, const char *line3 = NULL);
void drawMessageBox(const char *title, const std::vector<std::string> &lines, const char *hint);
void showMessage(const char *title, const std::vector<std::string> &lines, const char *hint);
bool confirmDialog(const char *question, const char *detail);
bool runKeyboard(const char *title, const char *hint, std::string &text, size_t maxLen);
void formatSize(uint64_t bytes, char *out, size_t outSize);
void drawScrollbar(int x, int y, int h, int total, int visible, int top);
bool endsWithCI(const std::string &s, const char *suffix);
bool startsWith(const std::string &s, const char *prefix);

// ---------------------------------------------------------------------------
// File helpers (fsutil.cpp)
// ---------------------------------------------------------------------------

struct FileEntry
{
    std::string name;
    std::string path;
    bool isDir;
    uint64_t size;
};

bool pathExists(const std::string &p);
bool isDirectory(const std::string &p);
bool ensureDir(const std::string &p);
bool makeDir(const std::string &p);
bool listDir(const std::string &path, std::vector<FileEntry> &out, std::string &err);
bool removeRecursive(const std::string &p, std::string &err);
bool copyPath(const std::string &src, const std::string &dst, std::string &err);
bool movePath(const std::string &src, const std::string &dst, std::string &err);
bool renamePath(const std::string &src, const std::string &dst, std::string &err);
uint64_t calcSize(const std::string &p);
bool getFreeSpace(const std::string &path, uint64_t &total, uint64_t &freeBytes);
std::string uniqueDest(const std::string &dir, const std::string &name);
std::string baseName(const std::string &p);
std::string dirName(const std::string &p);
std::string joinPath(const std::string &dir, const std::string &name);

// ---------------------------------------------------------------------------
// Screens
// ---------------------------------------------------------------------------

enum class Screen
{
    Exit,
    Home,
    Cheats,
    Files,
    Pkg,
    Network,
    Extras,
    Info,
    Clock,
    PadTest,
    Dvd,
    Colors,
    Coin,
    About
};

Screen screenHome();
Screen screenCheats();
Screen screenFiles();
Screen screenPkg();
Screen screenNetwork();
Screen screenExtras();
Screen screenInfo();
Screen screenClock();
Screen screenPadTest();
Screen screenDvd();
Screen screenColors();
Screen screenCoin();
Screen screenAbout();

int countInstalledCheats();
int totalCheatPacks();
std::string getLocalIp();
