// File manager screen: browse, copy, move, rename, delete, new folder.

#include "app.h"

#include <stdio.h>
#include <string.h>
#include <orbis/Pad.h>

struct Location
{
    const char *path;
    const char *label;
    const char *desc;
};

static const Location kLocations[] = {
    {"/data", "DADOS DO GOLDHEN", "CHEATS, PKGS E CONFIGURACOES"},
    {"/data/GoldHEN/cheats", "CHEATS INSTALADOS", "PASTAS JSON, MC4 E SHN"},
    {"/data/pkg", "PKGS PARA INSTALAR", "O GOLDHEN INSTALA DAQUI"},
    {"/data/upload", "RECEBIDOS PELO SERVIDOR WEB", "ARQUIVOS ENVIADOS PELO NAVEGADOR"},
    {"/user/data", "DADOS DO USUARIO", "PASTA /user/data"},
    {"/user/data/GoldHEN/cheats", "CHEATS (CAMINHO 2)", "ALTERNATIVA /user/data"},
    {"/mnt/usb0", "PENDRIVE USB 1", "CONECTE O PENDRIVE ANTES"},
    {"/mnt/usb1", "PENDRIVE USB 2", "SEGUNDA ENTRADA USB"},
    {"/mnt/ext0", "HD EXTERNO", "ARMAZENAMENTO EXTERNO"},
    {"/", "RAIZ DO SISTEMA", "AVANCADO - TODAS AS PASTAS"},
};
static const int kLocationCount = (int)(sizeof(kLocations) / sizeof(kLocations[0]));

static std::string g_cwd;
static std::vector<FileEntry> g_entries;
static int g_sel = 0;
static int g_top = 0;
static bool g_showLocations = true;
static int g_locSel = 0;
static int g_locTop = 0;

static std::string g_clipPath;
static int g_clipMode = 0; // 1 = copiar, 2 = mover/recortar

static const int kVisibleRows = 10;
static const int kRowY = 166;
static const int kRowH = 62;
static const int kRowStep = 66;

static void drawProgress(const char *name, uint64_t done, uint64_t total)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("TRANSFERINDO ARQUIVOS", "NAO DESLIGUE O PS4 NEM RETIRE O PENDRIVE");

    g_scene->FillRectangle(260, 340, 1400, 360, kPanel);
    g_scene->FillRectangle(260, 340, 1400, 4, kAccent);

    drawText(310, 380, "ARQUIVO:", 2, kMuted);
    drawTextClipped(310, 412, name, 3, kText, 1300);

    int pct = 0;
    if (total > 0)
        pct = (int)((done * 100ULL) / total);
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

static void clampTop()
{
    int count = (int)g_entries.size();
    if (g_sel < 0)
        g_sel = 0;
    if (g_sel >= count)
        g_sel = count > 0 ? count - 1 : 0;

    if (g_sel < g_top)
        g_top = g_sel;
    if (g_sel >= g_top + kVisibleRows)
        g_top = g_sel - kVisibleRows + 1;
    if (g_top < 0)
        g_top = 0;
    if (g_top > count - kVisibleRows)
        g_top = count - kVisibleRows;
    if (g_top < 0)
        g_top = 0;
}

static bool refreshDir(std::string &err)
{
    bool ok = listDir(g_cwd, g_entries, err);
    clampTop();
    return ok;
}

static void drawLocations(int sel, int top, const char *status, bool isErr)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("ARQUIVOS", "ESCOLHA UM LOCAL - PENDRIVE PRECISA ESTAR CONECTADO");

    for (int i = 0; i < kLocationCount; i++)
    {
        if (i < top || i >= top + kVisibleRows)
            continue;

        int row = i - top;
        int y = kRowY + row * kRowStep;
        bool s = (i == sel);

        g_scene->FillRectangle(100, y, 1720, kRowH, s ? kPanelSel : kPanel);
        if (s)
            g_scene->FillRectangle(100, y, 10, kRowH, kAccent);

        drawText(130, y + 6, kLocations[i].label, 3, s ? kText : kMuted);
        drawTextClipped(132, y + 38, kLocations[i].desc, 2, kMuted, 1100);

        bool exists = pathExists(kLocations[i].path);
        const char *tag = exists ? "OK" : "AUSENTE";
        drawTextRight(1790, y + 20, tag, 2, exists ? kAccent : kError);
    }

    drawScrollbar(1836, kRowY, kVisibleRows * kRowStep - 4, kLocationCount, kVisibleRows, top);

    if (status && status[0])
        drawTextClipped(104, 850, status, 2, isErr ? kError : kWarn, 1712);

    drawFooter("SETAS: NAVEGAR   X: ABRIR   O: VOLTAR",
               "DICA: USE O FTP DO GOLDHEN (PORTA 2121) OU O SERVIDOR WEB (TELA REDE) PARA MANDAR ARQUIVOS",
               kMuted);
}

static void drawBrowse(const char *status, bool isErr)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("ARQUIVOS", NULL);
    drawTextClipped(104, 100, g_cwd.c_str(), 2, kMuted, 1120);

    uint64_t total = 0, freeB = 0;
    if (getFreeSpace(g_cwd, total, freeB))
    {
        char a[32], b[32], line[96];
        formatSize(freeB, a, sizeof(a));
        formatSize(total, b, sizeof(b));
        snprintf(line, sizeof(line), "LIVRE: %s DE %s", a, b);
        drawTextRight(1820, 100, line, 2, kMuted);
    }

    if (g_entries.empty())
    {
        drawTextCenter(440, "PASTA VAZIA", 4, kMuted);
        drawTextCenter(510, "APERTE TRIANGULO PARA NOVA PASTA OU QUADRADO PARA COLAR", 2, kMuted);
    }

    for (int i = g_top; i < (int)g_entries.size() && i < g_top + kVisibleRows; i++)
    {
        int row = i - g_top;
        int y = kRowY + row * kRowStep;
        bool s = (i == g_sel);
        const FileEntry &e = g_entries[i];

        g_scene->FillRectangle(100, y, 1720, kRowH, s ? kPanelSel : kPanel);
        if (s)
            g_scene->FillRectangle(100, y, 10, kRowH, kAccent);

        Color nameColor = e.isDir ? (s ? kText : kCyan) : (s ? kText : kMuted);
        drawTextClipped(130, y + 18, e.name.c_str(), 3, nameColor, 1280);

        if (e.isDir)
        {
            drawTextRight(1790, y + 22, "<PASTA>", 2, kAccent);
        }
        else
        {
            char sz[32];
            formatSize(e.size, sz, sizeof(sz));
            drawTextRight(1790, y + 22, sz, 2, kMuted);
        }
    }

    drawScrollbar(1836, kRowY, kVisibleRows * kRowStep - 4, (int)g_entries.size(), kVisibleRows, g_top);

    if (status && status[0])
        drawTextClipped(104, 850, status, 2, isErr ? kError : kWarn, 1712);

    char clip[256];
    if (!g_clipPath.empty())
        snprintf(clip, sizeof(clip), "AREA DE TRANSFERENCIA (%s): %s - QUADRADO PARA COLAR AQUI",
                 g_clipMode == 2 ? "MOVER" : "COPIAR", g_clipPath.c_str());
    else
        snprintf(clip, sizeof(clip), "TRIANGULO: MENU DE ACOES (COPIAR, RECORTAR, RENOMEAR, APAGAR, NOVA PASTA)");

    drawFooter("X: ABRIR   TRIANGULO: MENU   QUADRADO: COLAR   O: VOLTAR", clip,
               g_clipPath.empty() ? kMuted : kAccent,
               "DICA: O SERVIDOR WEB (TELA REDE) RECEBE ARQUIVOS DO CELULAR/PC SEM INSTALAR NADA");
}

// Action ids
enum
{
    ACT_OPEN = 1,
    ACT_COPY,
    ACT_CUT,
    ACT_PASTE,
    ACT_RENAME,
    ACT_DELETE,
    ACT_NEWFOLDER,
    ACT_PROPS,
    ACT_CANCEL,
};

struct ActionItem
{
    int id;
    const char *label;
    bool enabled;
};

static int runActionMenu(const std::vector<ActionItem> &items)
{
    int sel = 0;
    bool dirty = true;

    for (;;)
    {
        pollInput();

        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            sel = (sel + (int)items.size() - 1) % (int)items.size();
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            sel = (sel + 1) % (int)items.size();
            dirty = true;
        }
        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (items[sel].enabled)
                return items[sel].id;
        }
        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TRIANGLE | ORBIS_PAD_BUTTON_OPTIONS))
            return ACT_CANCEL;

        if (dirty)
        {
            // draw over the current frame: redraw background list first
            drawBrowse("", false);

            int boxW = 900;
            int boxX = (1920 - boxW) / 2;
            int rowH = 52;
            int boxH = 100 + (int)items.size() * rowH + 20;
            int boxY = (1080 - boxH) / 2;
            if (boxY < 160) boxY = 160;

            g_scene->FillRectangle(boxX, boxY, boxW, boxH, kPanel);
            g_scene->FillRectangle(boxX, boxY, boxW, 4, kAccent);

            drawTextClipped(boxX + 36, boxY + 26, "ACOES", 4, kText, boxW - 72);
            g_scene->FillRectangle(boxX + 30, boxY + 78, boxW - 60, 2, kPanelSel);

            for (int i = 0; i < (int)items.size(); i++)
            {
                int y = boxY + 94 + i * rowH;
                bool s = (i == sel);
                g_scene->FillRectangle(boxX + 30, y, boxW - 60, rowH - 6, s ? kAccent : kBg);
                Color tc = s ? kBg : (items[i].enabled ? kText : kMuted);
                drawText(boxX + 54, y + 9, items[i].label, 3, tc);
            }

            drawTextCenter(850, "X: ESCOLHER   O: FECHAR", 2, kWarn);
            dirty = false;
        }
        presentFrame();
    }
}

static void showProps(const FileEntry &e)
{
    std::vector<std::string> lines;
    char sz[32];
    char buf[512];

    lines.push_back("NOME: " + e.name);
    lines.push_back("CAMINHO: " + e.path);
    lines.push_back(std::string("TIPO: ") + (e.isDir ? "PASTA" : "ARQUIVO"));

    if (e.isDir)
    {
        lines.push_back("TAMANHO: (PASTA - CALCULADO SOZINHO NO MENU)");
    }
    else
    {
        formatSize(e.size, sz, sizeof(sz));
        snprintf(buf, sizeof(buf), "TAMANHO: %s (%llu BYTES)", sz, (unsigned long long)e.size);
        lines.push_back(buf);
    }

    uint64_t total = 0, freeB = 0;
    if (getFreeSpace(e.isDir ? e.path : dirName(e.path), total, freeB))
    {
        char a[32], b[32];
        formatSize(freeB, a, sizeof(a));
        formatSize(total, b, sizeof(b));
        snprintf(buf, sizeof(buf), "ESPACO LIVRE NO LOCAL: %s DE %s", a, b);
        lines.push_back(buf);
    }

    showMessage("PROPRIEDADES", lines, "X OU O: FECHAR");
}

static bool validName(const std::string &name)
{
    if (name.empty() || name == "." || name == "..")
        return false;
    if (name.find('/') != std::string::npos)
        return false;
    return true;
}

static void performPaste(std::string &status, bool &statusErr)
{
    if (g_clipPath.empty())
    {
        status = "NADA COPIADO. SELECIONE UM ITEM, APERTE TRIANGULO E ESCOLHA COPIAR OU RECORTAR.";
        statusErr = true;
        return;
    }

    std::string src = g_clipPath;
    std::string name = baseName(src);
    std::string dst;
    std::string err;

    if (g_clipMode == 2 && dirName(src) == g_cwd)
    {
        status = "O ITEM JA ESTA NESTA PASTA.";
        statusErr = true;
        return;
    }

    if (g_clipMode == 2)
    {
        dst = joinPath(g_cwd, name);
        if (pathExists(dst))
        {
            status = "JA EXISTE '" + name + "' NESTA PASTA.";
            statusErr = true;
            return;
        }
    }
    else
    {
        dst = uniqueDest(g_cwd, name);
    }

    g_progressCb = drawProgress;
    bool ok = (g_clipMode == 2) ? movePath(src, dst, err) : copyPath(src, dst, err);
    g_progressCb = NULL;

    if (ok)
    {
        status = std::string(g_clipMode == 2 ? "MOVIDO PARA: " : "COPIADO PARA: ") + dst;
        statusErr = false;
        if (g_clipMode == 2)
        {
            g_clipPath.clear();
            g_clipMode = 0;
        }
    }
    else
    {
        status = "ERRO: " + err;
        statusErr = true;
    }
    refreshDir(err);
}

Screen screenFiles()
{
    std::string status;
    bool statusErr = false;
    bool dirty = true;

    if (g_showLocations)
        g_cwd = "/";

    for (;;)
    {
        pollInput();

        if (g_showLocations)
        {
            if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
            {
                g_locSel = (g_locSel + kLocationCount - 1) % kLocationCount;
                if (g_locSel < g_locTop) g_locTop = g_locSel;
                if (g_locSel >= g_locTop + kVisibleRows) g_locTop = g_locSel - kVisibleRows + 1;
                dirty = true;
            }
            if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
            {
                g_locSel = (g_locSel + 1) % kLocationCount;
                if (g_locSel < g_locTop) g_locTop = g_locSel;
                if (g_locSel >= g_locTop + kVisibleRows) g_locTop = g_locSel - kVisibleRows + 1;
                dirty = true;
            }

            if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
            {
                std::string path = kLocations[g_locSel].path;
                if (!pathExists(path) || !isDirectory(path))
                {
                    status = std::string("LOCAL NAO ENCONTRADO: ") + path + " (CONECTE O PENDRIVE OU CRIE A PASTA)";
                    statusErr = true;
                }
                else
                {
                    g_cwd = path;
                    g_sel = 0;
                    g_top = 0;
                    status.clear();
                    statusErr = false;
                    std::string err;
                    if (!refreshDir(err))
                    {
                        status = err;
                        statusErr = true;
                    }
                    else
                    {
                        g_showLocations = false;
                    }
                }
                dirty = true;
            }

            if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
                return Screen::Home;

            if (dirty)
            {
                drawLocations(g_locSel, g_locTop, status.c_str(), statusErr);
                dirty = false;
            }
            presentFrame();
            continue;
        }

        // Browse mode
        if (g_in.repeat & ORBIS_PAD_BUTTON_UP)
        {
            if (!g_entries.empty())
                g_sel = (g_sel + (int)g_entries.size() - 1) % (int)g_entries.size();
            clampTop();
            dirty = true;
        }
        if (g_in.repeat & ORBIS_PAD_BUTTON_DOWN)
        {
            if (!g_entries.empty())
                g_sel = (g_sel + 1) % (int)g_entries.size();
            clampTop();
            dirty = true;
        }

        // X: open folder or show file properties
        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (!g_entries.empty())
            {
                FileEntry e = g_entries[g_sel];
                if (e.isDir)
                {
                    g_cwd = e.path;
                    g_sel = 0;
                    g_top = 0;
                    status.clear();
                    statusErr = false;
                    std::string err;
                    if (!refreshDir(err))
                    {
                        status = err;
                        statusErr = true;
                    }
                }
                else
                {
                    showProps(e);
                }
                dirty = true;
            }
        }

        // Square: paste clipboard
        if (g_in.pressed & ORBIS_PAD_BUTTON_SQUARE)
        {
            performPaste(status, statusErr);
            dirty = true;
        }

        // Triangle: action menu
        if (g_in.pressed & ORBIS_PAD_BUTTON_TRIANGLE)
        {
            bool hasSel = !g_entries.empty();
            FileEntry e;
            if (hasSel)
                e = g_entries[g_sel];

            std::vector<ActionItem> items;
            if (hasSel)
            {
                if (e.isDir)
                    items.push_back({ACT_OPEN, "ABRIR PASTA", true});
                items.push_back({ACT_COPY, "COPIAR", true});
                items.push_back({ACT_CUT, "RECORTAR (MOVER)", true});
                items.push_back({ACT_PROPS, "PROPRIEDADES", true});
            }
            items.push_back({ACT_PASTE, "COLAR AQUI", !g_clipPath.empty()});
            if (hasSel)
            {
                items.push_back({ACT_RENAME, "RENOMEAR", true});
                items.push_back({ACT_DELETE, "APAGAR", true});
            }
            items.push_back({ACT_NEWFOLDER, "NOVA PASTA", true});
            items.push_back({ACT_CANCEL, "CANCELAR", true});

            int act = runActionMenu(items);

            if (act == ACT_OPEN && hasSel)
            {
                g_cwd = e.path;
                g_sel = 0;
                g_top = 0;
                status.clear();
                std::string err;
                if (!refreshDir(err))
                {
                    status = err;
                    statusErr = true;
                }
            }
            else if (act == ACT_COPY && hasSel)
            {
                g_clipPath = e.path;
                g_clipMode = 1;
                status = "COPIADO: " + e.name + " - VA PARA A PASTA DESTINO E APERTE QUADRADO.";
                statusErr = false;
            }
            else if (act == ACT_CUT && hasSel)
            {
                g_clipPath = e.path;
                g_clipMode = 2;
                status = "RECORTADO: " + e.name + " - VA PARA A PASTA DESTINO E APERTE QUADRADO.";
                statusErr = false;
            }
            else if (act == ACT_PROPS && hasSel)
            {
                showProps(e);
            }
            else if (act == ACT_PASTE)
            {
                performPaste(status, statusErr);
            }
            else if (act == ACT_RENAME && hasSel)
            {
                std::string newName = e.name;
                if (runKeyboard("RENOMEAR", "DIGITE O NOVO NOME E APERTE TRIANGULO", newName, 64))
                {
                    if (!validName(newName))
                    {
                        status = "NOME INVALIDO (NAO PODE CONTER / OU SER VAZIO).";
                        statusErr = true;
                    }
                    else if (newName == e.name)
                    {
                        status = "NOME NAO MUDOU.";
                        statusErr = false;
                    }
                    else
                    {
                        std::string err;
                        if (renamePath(e.path, joinPath(g_cwd, newName), err))
                        {
                            status = "RENOMEADO PARA: " + newName;
                            statusErr = false;
                        }
                        else
                        {
                            status = "ERRO: " + err;
                            statusErr = true;
                        }
                        refreshDir(err);
                    }
                }
            }
            else if (act == ACT_DELETE && hasSel)
            {
                std::string detail = e.name + "\n" + (e.isDir ? "PASTA E TODO O CONTEUDO DELA!" : "ARQUIVO!") + "\nISSO NAO TEM VOLTA.";
                if (confirmDialog("APAGAR?", detail.c_str()))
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
                    refreshDir(err);
                }
            }
            else if (act == ACT_NEWFOLDER)
            {
                std::string newName;
                if (runKeyboard("NOVA PASTA", "DIGITE O NOME DA PASTA E APERTE TRIANGULO", newName, 64))
                {
                    if (!validName(newName))
                    {
                        status = "NOME INVALIDO (NAO PODE CONTER / OU SER VAZIO).";
                        statusErr = true;
                    }
                    else if (pathExists(joinPath(g_cwd, newName)))
                    {
                        status = "JA EXISTE '" + newName + "' NESTA PASTA.";
                        statusErr = true;
                    }
                    else if (makeDir(joinPath(g_cwd, newName)))
                    {
                        status = "PASTA CRIADA: " + newName;
                        statusErr = false;
                        std::string err;
                        refreshDir(err);
                    }
                    else
                    {
                        status = "ERRO AO CRIAR PASTA (SEM PERMISSAO?)";
                        statusErr = true;
                    }
                }
            }
            dirty = true;
        }

        // Circle: up one folder / back to locations
        if (g_in.pressed & ORBIS_PAD_BUTTON_CIRCLE)
        {
            if (g_cwd == "/")
            {
                g_showLocations = true;
                status.clear();
                statusErr = false;
            }
            else
            {
                g_cwd = dirName(g_cwd);
                if (g_cwd.empty())
                    g_cwd = "/";
                g_sel = 0;
                g_top = 0;
                status.clear();
                statusErr = false;
                std::string err;
                if (!refreshDir(err))
                {
                    status = err;
                    statusErr = true;
                }
            }
            dirty = true;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_OPTIONS)
            return Screen::Home;

        if (dirty)
        {
            drawBrowse(status.c_str(), statusErr);
            dirty = false;
        }
        presentFrame();
    }
}
