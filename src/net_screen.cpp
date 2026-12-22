// Network screen: shows GoldHEN FTP info and runs a tiny HTTP upload server
// (port 8080) so files can be sent from a phone/PC browser.

#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/time.h>

#include <orbis/Pad.h>
#include <orbis/NetCtl.h>

std::string getLocalIp()
{
    static bool inited = false;
    if (!inited)
    {
        sceNetCtlInit();
        inited = true;
    }

    OrbisNetCtlInfo info;
    memset(&info, 0, sizeof(info));

    if (sceNetCtlGetInfo(ORBIS_NET_CTL_INFO_IP_ADDRESS, &info) != 0)
        return "SEM REDE";

    info.ip_address[15] = '\0';
    if (info.ip_address[0] == '\0')
        return "SEM REDE";

    std::string ip = info.ip_address;
    if (ip == "0.0.0.0")
        return "SEM REDE";
    return ip;
}

// ---------------------------------------------------------------------------
// HTTP upload server
// ---------------------------------------------------------------------------

static int g_srvFd = -1;
static bool g_srvRunning = false;
static std::string g_uploadDir = "/data/upload";
static std::string g_lastHttpMsg;

static void sendAll(int fd, const char *data, size_t len)
{
    size_t off = 0;
    while (off < len)
    {
        ssize_t n = send(fd, data + off, len - off, 0);
        if (n <= 0)
            break;
        off += (size_t)n;
    }
}

static std::string htmlEscape(const std::string &s)
{
    std::string out;
    out.reserve(s.size() + 16);
    for (size_t i = 0; i < s.size(); i++)
    {
        char c = s[i];
        switch (c)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += c; break;
        }
    }
    return out;
}

static std::string urlEncode(const std::string &s)
{
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (size_t i = 0; i < s.size(); i++)
    {
        unsigned char c = (unsigned char)s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
        {
            out += (char)c;
        }
        else
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

static std::string urlDecode(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); i++)
    {
        char c = s[i];
        if (c == '+')
        {
            out += ' ';
        }
        else if (c == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2]))
        {
            char h[3] = {s[i + 1], s[i + 2], 0};
            out += (char)strtol(h, NULL, 16);
            i += 2;
        }
        else
        {
            out += c;
        }
    }
    return out;
}

static std::string buildPage(const std::string &notice)
{
    std::string h;
    h += "<!doctype html><html><head><meta charset='utf-8'>";
    h += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
    h += "<title>PS4 Upload</title><style>";
    h += "body{font-family:sans-serif;background:#0e111c;color:#ebf0fa;margin:0;padding:24px}";
    h += "h1{color:#56dc80;margin:0 0 4px}small{color:#828eaa}";
    h += ".box{background:#181d2e;border-radius:12px;padding:20px;margin:16px 0;max-width:720px}";
    h += "input[type=file]{color:#ebf0fa;margin:12px 0;display:block;font-size:16px}";
    h += "button{background:#56dc80;color:#0e111c;border:0;border-radius:8px;padding:12px 22px;font-size:16px;font-weight:bold}";
    h += "li{margin:8px 0;word-break:break-all}a{color:#ff6e6e}";
    h += ".ok{color:#56dc80;font-weight:bold}.err{color:#ff6e6e;font-weight:bold}";
    h += "</style></head><body>";
    h += "<h1>PS4 Upload</h1><small>PS4 Manager - envie arquivos para o PS4 pelo navegador</small>";
    h += "<div class='box'>";
    if (!notice.empty())
        h += "<p class='ok'>" + htmlEscape(notice) + "</p>";
    h += "<form method='POST' action='/upload' enctype='multipart/form-data'>";
    h += "<input type='file' name='file' multiple required>";
    h += "<button type='submit'>ENVIAR PARA O PS4</button></form>";
    h += "<small>Destino: " + htmlEscape(g_uploadDir) + "</small></div>";
    h += "<div class='box'><b>Arquivos recebidos</b><ul>";
    std::vector<FileEntry> entries;
    std::string err;
    if (listDir(g_uploadDir, entries, err))
    {
        for (size_t i = 0; i < entries.size(); i++)
        {
            const FileEntry &e = entries[i];
            if (e.isDir)
                continue;
            char sz[32];
            formatSize(e.size, sz, sizeof(sz));
            h += "<li>" + htmlEscape(e.name) + " <small>(" + sz + ")</small> <a href='/del?name=" +
                 urlEncode(e.name) + "'>apagar</a></li>";
        }
    }
    h += "</ul></div></body></html>";
    return h;
}

static void sendResponse(int fd, int code, const std::string &body)
{
    const char *status = "200 OK";
    if (code == 400) status = "400 Bad Request";
    else if (code == 404) status = "404 Not Found";
    else if (code == 500) status = "500 Internal Server Error";

    char hdr[512];
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %u\r\n"
                     "Connection: close\r\nCache-Control: no-store\r\n\r\n",
                     status, (unsigned int)body.size());
    if (n > 0)
        sendAll(fd, hdr, (size_t)n);
    sendAll(fd, body.data(), body.size());
}

struct HttpBuf
{
    int fd;
    std::vector<char> data;
    size_t pos;
    size_t bodyRemaining;
    bool eof;

    size_t avail() const { return data.size() - pos; }
    const char *ptr() const { return data.data() + pos; }

    void consume(size_t n)
    {
        pos += n;
        if (pos >= data.size())
        {
            data.clear();
            pos = 0;
        }
        else if (pos > 131072)
        {
            data.erase(data.begin(), data.begin() + pos);
            pos = 0;
        }
    }

    bool readMore()
    {
        if (eof || bodyRemaining == 0)
        {
            eof = true;
            return false;
        }
        char tmp[32768];
        size_t want = bodyRemaining < sizeof(tmp) ? bodyRemaining : sizeof(tmp);
        ssize_t n = recv(fd, tmp, (int)want, 0);
        if (n <= 0)
        {
            eof = true;
            return false;
        }
        data.insert(data.end(), tmp, tmp + n);
        bodyRemaining -= (size_t)n;
        return true;
    }

    bool ensure(size_t n)
    {
        while (avail() < n)
        {
            if (!readMore())
                return false;
        }
        return true;
    }

    size_t find(const char *needle, size_t needleLen)
    {
        if (avail() < needleLen)
            return std::string::npos;
        const char *p = ptr();
        size_t av = avail();
        for (size_t i = 0; i + needleLen <= av; i++)
        {
            if (memcmp(p + i, needle, needleLen) == 0)
                return i;
        }
        return std::string::npos;
    }
};

static std::string sanitizeFilename(const std::string &raw)
{
    std::string name = raw;
    size_t p = name.find_last_of("/\\");
    if (p != std::string::npos)
        name = name.substr(p + 1);

    std::string out;
    for (size_t i = 0; i < name.size(); i++)
    {
        unsigned char u = (unsigned char)name[i];
        char c = name[i];
        if (u < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*' ||
            c == '\\' || c == '/')
            out.push_back('_');
        else
            out.push_back(c);
    }

    while (!out.empty() && (out[0] == ' ' || out[0] == '.'))
        out.erase(out.begin());
    while (!out.empty() && out[out.size() - 1] == ' ')
        out.erase(out.size() - 1);

    if (out.empty())
        out = "arquivo";

    if (out.size() > 120)
    {
        std::string ext;
        size_t dot = out.find_last_of('.');
        if (dot != std::string::npos && out.size() - dot <= 12)
            ext = out.substr(dot);
        out = out.substr(0, 120 - ext.size()) + ext;
    }
    return out;
}

static bool findFilename(const std::string &headers, std::string &name)
{
    std::string lower = headers;
    for (size_t i = 0; i < lower.size(); i++)
        lower[i] = (char)tolower((unsigned char)lower[i]);

    size_t p = lower.find("filename=\"");
    if (p != std::string::npos)
    {
        size_t start = p + 10;
        size_t end = headers.find('"', start);
        if (end == std::string::npos)
            return false;
        name = headers.substr(start, end - start);
        return true;
    }

    p = lower.find("filename=");
    if (p == std::string::npos)
        return false;

    size_t start = p + 9;
    size_t end = headers.find("\r\n", start);
    if (end == std::string::npos)
        end = headers.size();
    name = headers.substr(start, end - start);
    while (!name.empty() && (name[0] == ' ' || name[0] == '"'))
        name.erase(name.begin());
    while (!name.empty() && (name[name.size() - 1] == ' ' || name[name.size() - 1] == '"'))
        name.erase(name.size() - 1);
    return true;
}

static bool parseMultipart(HttpBuf &b, const std::string &boundary, std::vector<std::string> &saved, std::string &err)
{
    std::string first = "--" + boundary;

    while (b.avail() < first.size() + 8192 && !b.eof)
        b.readMore();

    size_t p = b.find(first.data(), first.size());
    if (p == std::string::npos)
    {
        err = "BOUNDARY NAO ENCONTRADO";
        return false;
    }
    b.consume(p + first.size());

    if (!b.ensure(2))
    {
        err = "DADOS INCOMPLETOS";
        return false;
    }
    if (b.ptr()[0] == '-' && b.ptr()[1] == '-')
        return true; // empty upload
    b.consume(2);    // CRLF after boundary

    std::string delim = "\r\n--" + boundary;

    for (;;)
    {
        size_t hdrEnd = std::string::npos;
        for (;;)
        {
            p = b.find("\r\n\r\n", 4);
            if (p != std::string::npos)
            {
                hdrEnd = p;
                break;
            }
            if (b.avail() > 16384)
            {
                err = "CABECALHO MUITO GRANDE";
                return false;
            }
            if (!b.readMore())
                break;
        }
        if (hdrEnd == std::string::npos)
        {
            err = "CABECALHO DA PARTE INCOMPLETO";
            return false;
        }

        std::string partHeaders(b.ptr(), hdrEnd);
        b.consume(hdrEnd + 4);

        std::string filename;
        bool hasFile = findFilename(partHeaders, filename);

        FILE *f = NULL;
        std::string finalName;
        if (hasFile)
        {
            filename = sanitizeFilename(filename);
            finalName = uniqueDest(g_uploadDir, filename);
            f = fopen(finalName.c_str(), "wb");
            if (!f)
            {
                err = "ERRO AO CRIAR ARQUIVO (SEM PERMISSAO?)";
                return false;
            }
        }

        bool ok = true;
        bool found = false;
        size_t dlen = delim.size();

        for (;;)
        {
            p = b.find(delim.data(), dlen);
            if (p != std::string::npos)
            {
                if (f && p > 0)
                {
                    if (fwrite(b.ptr(), 1, p, f) != p)
                        ok = false;
                }
                b.consume(p + dlen);
                found = true;
                break;
            }

            size_t av = b.avail();
            size_t keep = dlen - 1;
            if (av > keep)
            {
                size_t writeN = av - keep;
                if (f)
                {
                    if (fwrite(b.ptr(), 1, writeN, f) != writeN)
                        ok = false;
                }
                b.consume(writeN);
            }

            if (!b.readMore())
                break;
        }

        if (!found)
        {
            if (f)
            {
                if (b.avail() > 0)
                    fwrite(b.ptr(), 1, b.avail(), f);
                fclose(f);
                unlink(finalName.c_str());
            }
            b.consume(b.avail());
            err = "UPLOAD INCOMPLETO";
            return false;
        }

        if (f)
        {
            if (fclose(f) != 0)
                ok = false;
            if (!ok)
            {
                unlink(finalName.c_str());
                err = "ERRO DE ESCRITA (SEM ESPACO?)";
                return false;
            }
            saved.push_back(baseName(finalName));
        }

        if (!b.ensure(2))
        {
            err = "FIM INESPERADO";
            return false;
        }
        if (b.ptr()[0] == '-' && b.ptr()[1] == '-')
            break; // final boundary
        b.consume(2); // CRLF before next part
    }

    return true;
}

static void handleClient(int cfd)
{
    std::string raw;
    char tmp[4096];
    size_t headerEnd = std::string::npos;

    while (headerEnd == std::string::npos && raw.size() < 32768)
    {
        ssize_t n = recv(cfd, tmp, sizeof(tmp), 0);
        if (n <= 0)
            break;
        raw.append(tmp, (size_t)n);
        headerEnd = raw.find("\r\n\r\n");
    }

    if (headerEnd == std::string::npos)
        return;

    std::string headers = raw.substr(0, headerEnd);
    std::string leftover = raw.substr(headerEnd + 4);

    size_t lineEnd = headers.find("\r\n");
    std::string reqLine = (lineEnd == std::string::npos) ? headers : headers.substr(0, lineEnd);

    size_t sp1 = reqLine.find(' ');
    size_t sp2 = (sp1 == std::string::npos) ? std::string::npos : reqLine.find(' ', sp1 + 1);
    std::string method = (sp1 == std::string::npos) ? "" : reqLine.substr(0, sp1);
    std::string target = (sp1 == std::string::npos)
                             ? "/"
                             : reqLine.substr(sp1 + 1, (sp2 == std::string::npos) ? std::string::npos : sp2 - sp1 - 1);

    std::string lower = headers;
    for (size_t i = 0; i < lower.size(); i++)
        lower[i] = (char)tolower((unsigned char)lower[i]);

    size_t contentLength = 0;
    size_t clPos = lower.find("content-length:");
    if (clPos != std::string::npos)
    {
        const char *p = lower.c_str() + clPos + 15;
        while (*p == ' ' || *p == '\t')
            p++;
        contentLength = (size_t)strtoull(p, NULL, 10);
    }

    std::string contentType;
    size_t ctPos = lower.find("content-type:");
    if (ctPos != std::string::npos)
    {
        size_t start = ctPos + 13;
        size_t end = headers.find("\r\n", start);
        if (end == std::string::npos)
            end = headers.size();
        contentType = headers.substr(start, end - start);
        while (!contentType.empty() && (contentType[0] == ' ' || contentType[0] == '\t'))
            contentType.erase(contentType.begin());
    }

    bool expect100 = lower.find("expect: 100-continue") != std::string::npos;

    std::string path = target;
    std::string query;
    size_t q = target.find('?');
    if (q != std::string::npos)
    {
        path = target.substr(0, q);
        query = target.substr(q + 1);
    }

    if (method == "GET" && path == "/del")
    {
        std::string name;
        size_t np = query.find("name=");
        if (np != std::string::npos)
        {
            size_t end = query.find('&', np + 5);
            name = urlDecode(query.substr(np + 5, end == std::string::npos ? std::string::npos : end - (np + 5)));
        }

        bool okDel = false;
        if (!name.empty() && name.find('/') == std::string::npos && name.find('\\') == std::string::npos &&
            name != "." && name != "..")
        {
            std::string full = joinPath(g_uploadDir, name);
            if (pathExists(full) && !isDirectory(full))
                okDel = (unlink(full.c_str()) == 0);
        }

        g_lastHttpMsg = okDel ? ("APAGADO: " + name) : "NAO CONSEGUI APAGAR O ARQUIVO";
        sendResponse(cfd, 200, buildPage(okDel ? ("Arquivo apagado: " + name) : "Arquivo nao encontrado."));
        return;
    }

    if (method == "POST" && path == "/upload")
    {
        if (expect100)
            sendAll(cfd, "HTTP/1.1 100 Continue\r\n\r\n", 25);

        std::string boundary;
        size_t bp = contentType.find("boundary=");
        if (bp != std::string::npos)
        {
            boundary = contentType.substr(bp + 9);
            size_t semi = boundary.find(';');
            if (semi != std::string::npos)
                boundary = boundary.substr(0, semi);
            while (!boundary.empty() && (boundary[0] == ' ' || boundary[0] == '"'))
                boundary.erase(boundary.begin());
            while (!boundary.empty() && (boundary[boundary.size() - 1] == ' ' || boundary[boundary.size() - 1] == '"'))
                boundary.erase(boundary.size() - 1);
        }

        if (boundary.empty() || contentLength == 0)
        {
            g_lastHttpMsg = "UPLOAD INVALIDO (SEM ARQUIVO)";
            sendResponse(cfd, 400, buildPage("Envie pelo menos um arquivo."));
            return;
        }

        HttpBuf buf;
        buf.fd = cfd;
        buf.pos = 0;
        buf.eof = false;
        if (leftover.size() > contentLength)
            leftover.resize(contentLength);
        buf.data.assign(leftover.begin(), leftover.end());
        buf.bodyRemaining = contentLength - leftover.size();

        std::vector<std::string> saved;
        std::string err;
        bool ok = parseMultipart(buf, boundary, saved, err);

        if (ok && !saved.empty())
        {
            std::string names;
            for (size_t i = 0; i < saved.size(); i++)
            {
                if (i > 0)
                    names += ", ";
                names += saved[i];
            }
            g_lastHttpMsg = "RECEBIDO(S): " + names;
            sendResponse(cfd, 200, buildPage("Recebido(s) com sucesso: " + names));
        }
        else if (ok)
        {
            g_lastHttpMsg = "NENHUM ARQUIVO RECEBIDO";
            sendResponse(cfd, 200, buildPage("Nenhum arquivo selecionado."));
        }
        else
        {
            g_lastHttpMsg = "ERRO NO UPLOAD: " + err;
            sendResponse(cfd, 400, buildPage("Erro no upload: " + err));
        }
        return;
    }

    if (method == "GET" && path == "/")
    {
        sendResponse(cfd, 200, buildPage(""));
        return;
    }

    sendResponse(cfd, 404, "<html><body><h1>404</h1><p>Use / para enviar arquivos.</p></body></html>");
}

static bool startServer()
{
    if (g_srvRunning)
        return true;

    if (ensureDir("/data/upload"))
        g_uploadDir = "/data/upload";
    else if (ensureDir("/user/data/upload"))
        g_uploadDir = "/user/data/upload";
    else
        return false;

    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return false;

    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_len = (uint8_t)sizeof(addr);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0)
    {
        close(fd);
        return false;
    }
    if (listen(fd, 4) != 0)
    {
        close(fd);
        return false;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    g_srvFd = fd;
    g_srvRunning = true;
    return true;
}

static void stopServer()
{
    if (g_srvFd >= 0)
        close(g_srvFd);
    g_srvFd = -1;
    g_srvRunning = false;
}

static bool httpPoll()
{
    if (!g_srvRunning || g_srvFd < 0)
        return false;

    struct sockaddr_in cli;
    socklen_t clen = sizeof(cli);
    int cfd = accept(g_srvFd, (struct sockaddr *)&cli, &clen);
    if (cfd < 0)
        return false;

    struct timeval tv;
    tv.tv_sec = 10;
    tv.tv_usec = 0;
    setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    g_lastHttpMsg.clear();
    handleClient(cfd);
    close(cfd);
    return true;
}

// ---------------------------------------------------------------------------
// Screen
// ---------------------------------------------------------------------------

static void drawPanel(int x, int y, int w, int h, Color accent)
{
    g_scene->FillRectangle(x, y, w, h, kPanel);
    g_scene->FillRectangle(x, y, w, 4, accent);
}

static void drawNetScreen(const std::string &ip, const char *status, bool isErr)
{
    g_scene->FrameBufferFill(kBg);
    drawHeader("REDE / FTP", "TRANSFIRA ARQUIVOS DO PC OU CELULAR PARA O PS4");

    // Left: GoldHEN FTP
    int lx = 100, ly = 170, lw = 840, lh = 690;
    drawPanel(lx, ly, lw, lh, kAccent);

    drawText(lx + 36, ly + 26, "GOLDHEN FTP (SEMPRE ATIVO)", 3, kAccent);
    g_scene->FillRectangle(lx + 30, ly + 66, lw - 60, 2, kPanelSel);

    drawText(lx + 36, ly + 92, "HOST (IP DO PS4):", 2, kMuted);
    drawText(lx + 36, ly + 120, ip.c_str(), 5, ip == "SEM REDE" ? kError : kText);

    drawText(lx + 36, ly + 210, "PORTA:", 2, kMuted);
    drawText(lx + 220, ly + 202, "2121", 4, kWarn);

    drawText(lx + 36, ly + 262, "USUARIO:", 2, kMuted);
    drawText(lx + 220, ly + 256, "anonymous", 3, kText);

    drawText(lx + 36, ly + 310, "SENHA:", 2, kMuted);
    drawText(lx + 220, ly + 304, "(EM BRANCO)", 3, kText);

    drawText(lx + 36, ly + 358, "MODO:", 2, kMuted);
    drawText(lx + 220, ly + 352, "PASSIVO", 3, kText);

    g_scene->FillRectangle(lx + 30, ly + 404, lw - 60, 2, kPanelSel);

    drawText(lx + 36, ly + 424, "COMO USAR:", 2, kAccent);
    drawTextClipped(lx + 36, ly + 452, "NO PC: FILEZILLA OU WINSCP", 2, kText, lw - 72);
    drawTextClipped(lx + 36, ly + 480, "NO CELULAR: APP DE FTP (MATERIAL FILES, FTP MANAGER...)", 2, kText, lw - 72);
    drawTextClipped(lx + 36, ly + 508, "HOST = IP ACIMA | PORTA = 2121 | USUARIO = anonymous", 2, kMuted, lw - 72);
    drawTextClipped(lx + 36, ly + 536, "SENHA = VAZIA | MODO PASSIVO", 2, kMuted, lw - 72);
    drawTextClipped(lx + 36, ly + 574, "DESTINOS UTEIS:", 2, kAccent, lw - 72);
    drawTextClipped(lx + 36, ly + 604, "/data/pkg (PKGs)  /data/upload (arquivos)", 2, kText, lw - 72);
    drawTextClipped(lx + 36, ly + 632, "/data/GoldHEN/cheats/json (cheats)", 2, kText, lw - 72);
    drawTextClipped(lx + 36, ly + 668, "O FTP E DO GOLDHEN: FUNCIONA MESMO FORA DESTE APP.", 2, kWarn, lw - 72);

    // Right: embedded web server
    int rx = 980, ry = 170, rw = 840, rh = 690;
    drawPanel(rx, ry, rw, rh, kBlue);

    drawText(rx + 36, ry + 26, "SERVIDOR WEB DESTE APP", 3, kBlue);
    g_scene->FillRectangle(rx + 30, ry + 66, rw - 60, 2, kPanelSel);

    drawText(rx + 36, ry + 92, "STATUS:", 2, kMuted);
    drawText(rx + 200, ry + 82, g_srvRunning ? "LIGADO" : "DESLIGADO", 4, g_srvRunning ? kAccent : kMuted);

    if (g_srvRunning)
    {
        drawText(rx + 36, ry + 160, "ABRA NO NAVEGADOR DO CELULAR OU PC:", 2, kMuted);
        char url[128];
        snprintf(url, sizeof(url), "http://%s:8080", ip.c_str());
        drawText(rx + 36, ry + 192, url, 4, kWarn);

        drawText(rx + 36, ry + 264, "ARQUIVOS RECEBIDOS VAO PARA:", 2, kMuted);
        drawTextClipped(rx + 36, ry + 294, g_uploadDir.c_str(), 3, kText, rw - 72);

        g_scene->FillRectangle(rx + 30, ry + 346, rw - 60, 2, kPanelSel);

        drawText(rx + 36, ry + 366, "COMO USAR:", 2, kAccent);
        drawTextClipped(rx + 36, ry + 398, "1. DIGITE O ENDERECO ACIMA NO NAVEGADOR", 2, kText, rw - 72);
        drawTextClipped(rx + 36, ry + 430, "2. ESCOLHA O ARQUIVO (PODE ESCOLHER VARIOS)", 2, kText, rw - 72);
        drawTextClipped(rx + 36, ry + 462, "3. TOQUE EM ENVIAR PARA O PS4", 2, kText, rw - 72);
        drawTextClipped(rx + 36, ry + 494, "4. O ARQUIVO APARECE NA LISTA E NA PASTA /data/upload", 2, kText, rw - 72);

        drawTextClipped(rx + 36, ry + 550, "DEIXE ESTA TELA ABERTA DURANTE O ENVIO!", 2, kWarn, rw - 72);
        drawTextClipped(rx + 36, ry + 582, "ACEITA VARIOS ARQUIVOS DE UMA VEZ (INCLUSIVE PKG GRANDE).", 2, kMuted, rw - 72);
        drawTextClipped(rx + 36, ry + 614, "TAMBEM DA PARA APAGAR OS ARQUIVOS PELO PROPRIO NAVEGADOR.", 2, kMuted, rw - 72);
    }
    else
    {
        drawTextClipped(rx + 36, ry + 170, "APERTE X PARA LIGAR O SERVIDOR WEB.", 3, kWarn, rw - 72);
        g_scene->FillRectangle(rx + 30, ry + 226, rw - 60, 2, kPanelSel);

        drawText(rx + 36, ry + 250, "PARA QUE SERVE:", 2, kAccent);
        drawTextClipped(rx + 36, ry + 286, "ENVIAR ARQUIVOS DO CELULAR OU PC PELO NAVEGADOR,", 2, kText, rw - 72);
        drawTextClipped(rx + 36, ry + 318, "SEM INSTALAR NENHUM APP E SEM CONFIGURAR FTP.", 2, kText, rw - 72);
        drawTextClipped(rx + 36, ry + 366, "PORTA: 8080 (HTTP)", 2, kMuted, rw - 72);
        drawTextClipped(rx + 36, ry + 398, "DESTINO: /data/upload", 2, kMuted, rw - 72);
        std::string example = "EXEMPLO: http://" + ip + ":8080";
        drawTextClipped(rx + 36, ry + 446, example.c_str(), 2, kMuted, rw - 72);
        drawTextClipped(rx + 36, ry + 510, "IMPORTANTE: O SERVIDOR SO FUNCIONA ENQUANTO ESTA TELA", 2, kWarn, rw - 72);
        drawTextClipped(rx + 36, ry + 542, "ESTIVER ABERTA. PARA ARQUIVOS GRANDES USE O FTP DO GOLDHEN.", 2, kWarn, rw - 72);
    }

    if (status && status[0])
        drawTextClipped(104, 872, status, 2, isErr ? kError : kAccent, 1712);

    drawFooter("X: LIGAR/DESLIGAR SERVIDOR WEB   O: VOLTAR",
               "O SERVIDOR WEB PARA QUANDO VOCE SAI DESTA TELA (O FTP DO GOLDHEN CONTINUA)",
               kMuted);
}

Screen screenNetwork()
{
    std::string ip = getLocalIp();
    std::string status;
    bool statusErr = false;
    bool dirty = true;
    int lastIpFrame = -1000;

    for (;;)
    {
        pollInput();

        if (g_frameID - lastIpFrame >= 60)
        {
            std::string newIp = getLocalIp();
            if (newIp != ip)
            {
                ip = newIp;
                dirty = true;
            }
            lastIpFrame = g_frameID;
        }

        if (g_in.pressed & ORBIS_PAD_BUTTON_CROSS)
        {
            if (g_srvRunning)
            {
                stopServer();
                status = "SERVIDOR WEB DESLIGADO.";
                statusErr = false;
            }
            else
            {
                if (startServer())
                {
                    status = "SERVIDOR WEB LIGADO! ABRA O ENDERECO NO NAVEGADOR.";
                    statusErr = false;
                }
                else
                {
                    status = "NAO CONSEGUI LIGAR O SERVIDOR (PORTA 8080 OCUPADA OU SEM REDE).";
                    statusErr = true;
                }
            }
            dirty = true;
        }

        if (g_in.pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS))
        {
            stopServer();
            return Screen::Home;
        }

        if (g_srvRunning)
        {
            std::string before = g_lastHttpMsg;
            if (httpPoll())
            {
                if (!g_lastHttpMsg.empty())
                {
                    status = g_lastHttpMsg;
                    statusErr = startsWith(g_lastHttpMsg, "ERRO");
                }
                dirty = true;
            }
            if (g_lastHttpMsg != before)
                dirty = true;
        }

        if (dirty)
        {
            drawNetScreen(ip, status.c_str(), statusErr);
            dirty = false;
        }
        presentFrame();
    }
}
