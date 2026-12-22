// PKG screen: finds .pkg files on the console / USB and installs them.

#include "app.h"

#include <stdio.h>
#include <string.h>
#include <orbis/Pad.h>
#include <orbis/AppInstUtil.h>

static const char *kScanDirs[] = {
    "/data/pkg",
    "/user/data/pkg",
    "/data/upload",
    "/mnt/usb0",
    "/mnt/usb0/pkg",
    "/mnt/usb1",
    "/mnt/usb1/pkg",
    "/mnt/ext0",
};
static const int kScanDirCount = (int)(sizeof(kScanDirs) / sizeof(kScanDirs[0]));

static const int kVisibleRows = 10;
static const int kRowY = 166;
static const int kRowH = 62;
static const int kRowStep = 66;

static void drawProgress(const char *name, uint64_t done, uint64_t total)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("COPIANDO PKG PARA /data/pkg", "NAO DESLIGUE O PS4 NEM RETIRE O PENDRIVE");

    g_scene->FillRectangle(260, 340, 1400, 360, kPanel);
    g_scene->FillRectangle(260, 340, 1400, 4, kBlue);

    drawText(310, 380, "ARQUIVO:", 2, kMuted);
    drawTextClipped(310, 412, name, 3, kText, 1300);

    int pct = total > 0 ? (int)((done * 100ULL) / total) : 0;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    char a[32], b[32], line[160];
    formatSize(done, a, sizeof(a));
    formatSize(total, b, sizeof(b));
    snprintf(line, sizeof(line), "%s / %s  (%d%%)", a, b, pct);
    drawText(310, 490, line, 3, kAccent);

    g_scene->FillRectangle(310, 560, 1300, 44, kBg);
    g_scene->FillRectangle(310, 560, 1300 * pct / 100, 44, kAccent);

    drawText(310, 640, "AGUARDE...", 2, kMuted);
    presentFrame();
}

static void scanPkgs(std::vector<FileEntry> &out)
{
    out.clear();

    for (int i = 0; i < kScanDirCount; i++)
    {
        if (!isDirectory(kScanDirs[i]))
            continue;

        std::vector<FileEntry> entries;
        std::string err;
        if (!listDir(kScanDirs[i], entries, err))
            continue;

        for (size_t j = 0; j < entries.size(); j++)
        {
            const FileEntry &e = entries[j];
            if (e.isDir || !endsWithCI(e.name, ".pkg"))
                continue;

            bool dup = false;
            for (size_t k = 0; k < out.size(); k++)
            {
                if (out[k].path == e.path)
                {
                    dup = true;
                    break;
                }
            }
            if (!dup)
                out.push_back(e);
        }
    }
}

static void clampTop(std::vector<FileEntry> &pkgs, int &sel, int &top)
{
    int count = (int)pkgs.size();
    if (sel < 0) sel = 0;
    if (sel >= count) sel = count > 0 ? count - 1 : 0;
    if (sel < top) top = sel;
    if (sel >= top + kVisibleRows) top = sel - kVisibleRows + 1;
    if (top < 0) top = 0;
    if (top > count - kVisibleRows) top = count - kVisibleRows;
    if (top < 0) top = 0;
}

static void drawPkgScreen(std::vector<FileEntry> &pkgs, int sel, int top, const char *status, bool isErr)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("INSTALAR PKG", "PKGs EM /data/pkg, /user/data/pkg, /data/upload E PENDRIVE");

    uint64_t total = 0, freeB = 0;
    if (getFreeSpace("/data", total, freeB))
    {
        char a[32], b[32], line[96];
        formatSize(freeB, a, sizeof(a));
        formatSize(total, b, sizeof(b));
        snprintf(line, sizeof(line), "LIVRE EM /data: %s DE %s", a, b);
        drawTextRight(1820, 100, line, 2, kMuted);
    }

    if (pkgs.empty())
    {
        drawTextCenter(300, "NENHUM PKG ENCONTRADO", 4, kWarn);
        drawTextCenter(380, "COLOQUE SEUS PKGs EM /data/pkg OU NA PASTA /pkg DO PENDRIVE", 2, kMuted);
        drawTextCenter(420, "OU ENVIE PELO FTP DO GOLDHEN (PORTA 2121) / SERVIDOR WEB (TELA REDE)", 2, kMuted);
        drawTextCenter(480, "PASTAS PROCURADAS:", 2, kAccent);
        drawTextCenter(516, "/data/pkg  /user/data/pkg  /data/upload", 2, kMuted);
        drawTextCenter(552, "/mnt/usb0  /mnt/usb0/pkg  /mnt/usb1  /mnt/usb1/pkg  /mnt/ext0", 2, kMuted);
    }

    for (int i = top; i < (int)pkgs.size() && i < top + kVisibleRows; i++)
    {
        int row = i - top;
        int y = kRowY + row * kRowStep;
        bool s = (i == sel);
        const FileEntry &e = pkgs[i];

        g_scene->FillRectangle(100, y, 1720, kRowH, s ? kPanelSel : kPanel);
        if (s)
            g_scene->FillRectangle(100, y, 10, kRowH, kBlue);

        drawTextClipped(130, y + 18, e.name.c_str(), 3, s ? kText : kMuted, 1280);

        char sz[32];
        formatSize(e.size, sz, sizeof(sz));
        drawTextRight(1790, y + 22, sz, 2, kMuted);
    }

    drawScrollbar(1836, kRowY, kVisibleRows * kRowStep - 4, (int)pkgs.size(), kVisibleRows, top);

    if (status && status[0])
        drawTextClipped(104, 850, status, 2, isErr ? kError : kWarn, 1712);

    drawFooter("X: INSTALAR   TRIANGULO: COPIAR P/ /data/pkg   QUADRADO: APAGAR   O: VOLTAR",
               "SE A INSTALACAO DIRETA FALHAR: COPIE COM TRIANGULO E USE DEBUG SETTINGS > PACKAGE INSTALLER",
               kMuted,
               "PKGs PRECISAM SER FAKE PKG (COMPATIVEIS COM GOLDHEN).");
}

Screen screenPkg()
{
    std::vector<FileEntry> pkgs;
    int sel = 0;
    int top = 0;
    bool dirty = true;
    std::string status;
    bool statusErr = false;

    scanPkgs(pkgs);
    clampTop(pkgs, sel, top);

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            if (!pkgs.empty())
                sel = (sel + (int)pkgs.size() - 1) % (int)pkgs.size();
            clampTop(pkgs, sel, top);
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            if (!pkgs.empty())
                sel = (sel + 1) % (int)pkgs.size();
            clampTop(pkgs, sel, top);
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (pkgs.empty())
            {
                status = "NENHUM PKG PARA INSTALAR.";
                statusErr = true;
            }
            else
            {
                FileEntry e = pkgs[sel];
                char sz[32];
                formatSize(e.size, sz, sizeof(sz));
                std::string detail = e.name + "\nTAMANHO: " + sz + "\nINSTALAR AGORA?";
                if (confirmDialog("INSTALAR PKG?", detail.c_str()))
                {
                    sceAppInstUtilInitialize();
                    int rc = sceAppInstUtilAppInstallPkg(e.path.c_str(), NULL);
                    char buf[300];
                    if (rc == 0)
                    {
                        snprintf(buf, sizeof(buf), "INSTALACAO INICIADA! ACOMPANHE AS NOTIFICACOES DO PS4.");
                        status = buf;
                        statusErr = false;
                    }
                    else
                    {
                        snprintf(buf, sizeof(buf),
                                 "FALHOU (0x%08X). TENTE COPIAR P/ /data/pkg (TRIANGULO) E USAR O PACKAGE INSTALLER DO GOLDHEN.",
                                 (unsigned int)rc);
                        status = buf;
                        statusErr = true;
                    }
                }
            }
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_TRIANGLE)
        {
            if (!pkgs.empty())
            {
                FileEntry e = pkgs[sel];
                if (dirName(e.path) == "/data/pkg")
                {
                    status = "ESSE PKG JA ESTA EM /data/pkg.";
                    statusErr = false;
                }
                else if (!ensureDir("/data/pkg"))
                {
                    status = "NAO CONSEGUI CRIAR /data/pkg.";
                    statusErr = true;
                }
                else
                {
                    std::string dst = uniqueDest("/data/pkg", e.name);
                    std::string err;
                    g_progressCb = drawProgress;
                    bool ok = copyPath(e.path, dst, err);
                    g_progressCb = NULL;

                    if (ok)
                    {
                        status = "COPIADO PARA: " + dst;
                        statusErr = false;
                    }
                    else
                    {
                        status = "ERRO: " + err;
                        statusErr = true;
                    }
                    scanPkgs(pkgs);
                    clampTop(pkgs, sel, top);
                }
            }
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_SQUARE)
        {
            if (!pkgs.empty())
            {
                FileEntry e = pkgs[sel];
                std::string detail = e.name + "\nAPAGAR ESSE PKG?\nISSO NAO TEM VOLTA.";
                if (confirmDialog("APAGAR PKG?", detail.c_str()))
                {
                    std::string err;
                    if (removeRecursive(e.path, err))
                    {
                        status = "APAGADO: " + e.name;
                        statusErr = false;
                    }
                    else
                    {
                        status = "ERRO: " + err;
                        statusErr = true;
                    }
                    scanPkgs(pkgs);
                    clampTop(pkgs, sel, top);
                }
            }
            dirty = true;
        }

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
            return Screen::Home;

        if (dirty)
        {
            drawPkgScreen(pkgs, sel, top, status.c_str(), statusErr);
            dirty = false;
        }
        presentFrame();
    }
}
