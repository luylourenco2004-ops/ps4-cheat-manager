#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <algorithm>
#include <ctype.h>

// ---------------------------------------------------------------------------
// Path helpers
// ---------------------------------------------------------------------------

std::string baseName(const std::string &p)
{
    size_t pos = p.find_last_of('/');
    if (pos == std::string::npos)
        return p;
    return p.substr(pos + 1);
}

std::string dirName(const std::string &p)
{
    size_t pos = p.find_last_of('/');
    if (pos == std::string::npos)
        return "";
    if (pos == 0)
        return "/";
    return p.substr(0, pos);
}

std::string joinPath(const std::string &dir, const std::string &name)
{
    if (dir.empty())
        return name;
    if (dir[dir.size() - 1] == '/')
        return dir + name;
    return dir + "/" + name;
}

bool pathExists(const std::string &p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool isDirectory(const std::string &p)
{
    struct stat st;
    if (stat(p.c_str(), &st) != 0)
        return false;
    return S_ISDIR(st.st_mode);
}

bool ensureDir(const std::string &p)
{
    if (p.empty())
        return false;

    char tmp[512];
    if (p.size() >= sizeof(tmp))
        return false;
    strcpy(tmp, p.c_str());

    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/')
    {
        tmp[len - 1] = '\0';
        len--;
    }

    for (char *q = tmp + 1; *q; q++)
    {
        if (*q == '/')
        {
            *q = '\0';
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
                return false;
            *q = '/';
        }
    }

    if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
        return false;

    return isDirectory(tmp);
}

bool makeDir(const std::string &p)
{
    if (p.empty())
        return false;
    return mkdir(p.c_str(), 0777) == 0;
}

static bool cmpEntry(const FileEntry &a, const FileEntry &b)
{
    if (a.isDir != b.isDir)
        return a.isDir > b.isDir;

    const char *pa = a.name.c_str();
    const char *pb = b.name.c_str();
    while (*pa && *pb)
    {
        int ca = tolower((unsigned char)*pa);
        int cb = tolower((unsigned char)*pb);
        if (ca != cb)
            return ca < cb;
        pa++;
        pb++;
    }
    return (unsigned char)*pa < (unsigned char)*pb;
}

bool listDir(const std::string &path, std::vector<FileEntry> &out, std::string &err)
{
    out.clear();

    DIR *dir = opendir(path.c_str());
    if (!dir)
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "ERRO AO ABRIR A PASTA (ERRNO %d)", errno);
        err = buf;
        return false;
    }

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL)
    {
        const char *name = ent->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;

        FileEntry e;
        e.name = name;
        e.path = joinPath(path, e.name);
        e.isDir = false;
        e.size = 0;

        struct stat st;
        if (stat(e.path.c_str(), &st) == 0)
        {
            e.isDir = S_ISDIR(st.st_mode);
            e.size = (uint64_t)st.st_size;
        }
        out.push_back(e);
    }
    closedir(dir);

    std::sort(out.begin(), out.end(), cmpEntry);
    return true;
}

uint64_t calcSize(const std::string &p)
{
    struct stat st;
    if (lstat(p.c_str(), &st) != 0)
        return 0;

    if (!S_ISDIR(st.st_mode))
        return (uint64_t)st.st_size;

    uint64_t total = 0;
    DIR *dir = opendir(p.c_str());
    if (!dir)
        return 0;

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL)
    {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;
        total += calcSize(joinPath(p, ent->d_name));
    }
    closedir(dir);
    return total;
}

bool removeRecursive(const std::string &p, std::string &err)
{
    struct stat st;
    if (lstat(p.c_str(), &st) != 0)
    {
        err = "ARQUIVO NAO ENCONTRADO";
        return false;
    }

    if (!S_ISDIR(st.st_mode))
    {
        if (unlink(p.c_str()) != 0)
        {
            char buf[128];
            snprintf(buf, sizeof(buf), "ERRO AO APAGAR (ERRNO %d)", errno);
            err = buf;
            return false;
        }
        return true;
    }

    DIR *dir = opendir(p.c_str());
    if (!dir)
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "ERRO AO ABRIR PASTA (ERRNO %d)", errno);
        err = buf;
        return false;
    }

    std::vector<std::string> names;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL)
    {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;
        names.push_back(ent->d_name);
    }
    closedir(dir);

    for (size_t i = 0; i < names.size(); i++)
    {
        if (!removeRecursive(joinPath(p, names[i]), err))
            return false;
    }

    if (rmdir(p.c_str()) != 0)
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "ERRO AO REMOVER PASTA (ERRNO %d)", errno);
        err = buf;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Copy with progress
// ---------------------------------------------------------------------------

static uint64_t s_done = 0;
static uint64_t s_total = 0;
static int s_tick = 0;

static void progressTick(const std::string &name, bool force)
{
    if (!g_progressCb)
        return;
    s_tick++;
    if (force || (s_tick % 8) == 0)
        g_progressCb(name.c_str(), s_done, s_total);
}

static bool copyFileInternal(const std::string &src, const std::string &dst, std::string &err)
{
    FILE *in = fopen(src.c_str(), "rb");
    if (!in)
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "ERRO AO ABRIR ORIGEM (ERRNO %d)", errno);
        err = buf;
        return false;
    }

    FILE *out = fopen(dst.c_str(), "wb");
    if (!out)
    {
        fclose(in);
        char buf[160];
        snprintf(buf, sizeof(buf), "ERRO AO CRIAR DESTINO (ERRNO %d)", errno);
        err = buf;
        return false;
    }

    const size_t kBufSize = 64 * 1024;
    char *buf = (char *)malloc(kBufSize);
    if (!buf)
    {
        fclose(in);
        fclose(out);
        unlink(dst.c_str());
        err = "SEM MEMORIA";
        return false;
    }

    std::string name = baseName(src);
    bool ok = true;
    size_t n;
    while ((n = fread(buf, 1, kBufSize, in)) > 0)
    {
        if (fwrite(buf, 1, n, out) != n)
        {
            char b[160];
            snprintf(b, sizeof(b), "ERRO DE ESCRITA (ERRNO %d)", errno);
            err = b;
            ok = false;
            break;
        }
        s_done += n;
        progressTick(name, false);
    }

    if (ok && ferror(in))
    {
        err = "ERRO DE LEITURA";
        ok = false;
    }

    free(buf);
    fclose(in);
    if (fclose(out) != 0 && ok)
    {
        err = "ERRO AO FECHAR ARQUIVO";
        ok = false;
    }

    if (!ok)
        unlink(dst.c_str());
    return ok;
}

static bool copyRecursiveInternal(const std::string &src, const std::string &dst, std::string &err)
{
    if (isDirectory(src))
    {
        if (!ensureDir(dst))
        {
            char buf[160];
            snprintf(buf, sizeof(buf), "ERRO AO CRIAR PASTA DESTINO (ERRNO %d)", errno);
            err = buf;
            return false;
        }

        std::vector<FileEntry> entries;
        std::string lerr;
        if (!listDir(src, entries, lerr))
        {
            err = lerr;
            return false;
        }

        for (size_t i = 0; i < entries.size(); i++)
        {
            if (!copyRecursiveInternal(entries[i].path, joinPath(dst, entries[i].name), err))
                return false;
        }
        return true;
    }

    return copyFileInternal(src, dst, err);
}

bool copyPath(const std::string &src, const std::string &dst, std::string &err)
{
    if (!pathExists(src))
    {
        err = "ORIGEM NAO ENCONTRADA";
        return false;
    }

    if (isDirectory(src))
    {
        std::string srcPrefix = src + "/";
        if (dst == src || startsWith(dst, srcPrefix.c_str()))
        {
            err = "NAO PODE COPIAR UMA PASTA PARA DENTRO DELA MESMA";
            return false;
        }
    }

    s_total = calcSize(src);
    s_done = 0;
    s_tick = 0;
    progressTick(baseName(src), true);

    bool ok = copyRecursiveInternal(src, dst, err);
    if (ok)
    {
        s_done = s_total;
        progressTick(baseName(src), true);
    }
    return ok;
}

bool movePath(const std::string &src, const std::string &dst, std::string &err)
{
    if (!pathExists(src))
    {
        err = "ORIGEM NAO ENCONTRADA";
        return false;
    }

    if (rename(src.c_str(), dst.c_str()) == 0)
        return true;

    // Cross-device move (e.g. pendrive -> /data): copy then remove.
    if (!copyPath(src, dst, err))
        return false;

    std::string rerr;
    if (!removeRecursive(src, rerr))
    {
        err = "COPIA OK, MAS NAO CONSEGUI APAGAR A ORIGEM: " + rerr;
        return false;
    }
    return true;
}

bool renamePath(const std::string &src, const std::string &dst, std::string &err)
{
    if (pathExists(dst))
    {
        err = "JA EXISTE UM ARQUIVO COM ESSE NOME";
        return false;
    }
    if (rename(src.c_str(), dst.c_str()) != 0)
    {
        char buf[160];
        snprintf(buf, sizeof(buf), "ERRO AO RENOMEAR (ERRNO %d)", errno);
        err = buf;
        return false;
    }
    return true;
}

bool getFreeSpace(const std::string &path, uint64_t &total, uint64_t &freeBytes)
{
    struct statvfs vfs;
    if (statvfs(path.c_str(), &vfs) != 0)
    {
        total = 0;
        freeBytes = 0;
        return false;
    }

    uint64_t unit = vfs.f_frsize ? (uint64_t)vfs.f_frsize : (uint64_t)vfs.f_bsize;
    total = (uint64_t)vfs.f_blocks * unit;
    freeBytes = (uint64_t)vfs.f_bavail * unit;
    return true;
}

std::string uniqueDest(const std::string &dir, const std::string &name)
{
    std::string candidate = joinPath(dir, name);
    if (!pathExists(candidate))
        return candidate;

    std::string stem = name;
    std::string ext;
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0)
    {
        stem = name.substr(0, dot);
        ext = name.substr(dot);
    }

    for (int i = 1; i < 10000; i++)
    {
        char suffix[32];
        snprintf(suffix, sizeof(suffix), " (%d)", i);
        candidate = joinPath(dir, stem + suffix + ext);
        if (!pathExists(candidate))
            return candidate;
    }

    return joinPath(dir, name);
}
