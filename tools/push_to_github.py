#!/usr/bin/env python3
"""Envia os arquivos do projeto para o GitHub usando a API (sem git, sem prompt de senha)."""
import base64
import json
import os
import sys
import urllib.error
import urllib.request

OWNER = "luylourenco2004-ops"
REPO = "ps4-cheat-manager"
BRANCH = "main"
API = "https://api.github.com"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SKIP_DIRS = {".git", "build", "__pycache__", "x64"}
SKIP_FILES = {"eboot.bin", "sce_sys/param.sfo"}


def api(method, path, token, data=None):
    body = json.dumps(data).encode("utf-8") if data is not None else None
    req = urllib.request.Request(API + path, data=body, method=method)
    req.add_header("Authorization", "Bearer " + token)
    req.add_header("Accept", "application/vnd.github+json")
    req.add_header("X-GitHub-Api-Version", "2022-11-28")
    req.add_header("User-Agent", "cheat-manager-pusher")
    if body is not None:
        req.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(req, timeout=90) as resp:
            raw = resp.read()
            return resp.status, (json.loads(raw) if raw else None)
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            payload = json.loads(raw)
        except Exception:
            payload = {"message": raw.decode("utf-8", errors="replace")}
        return e.code, payload
    except Exception as e:  # noqa: BLE001
        return 0, {"message": str(e)}


def fail(msg):
    print("\nERRO: " + msg)
    sys.exit(1)


def collect_files():
    files = []
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for name in filenames:
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, ROOT).replace(os.sep, "/")
            if rel in SKIP_FILES or rel.endswith((".pkg", ".gp4", ".o", ".elf", ".oelf")):
                continue
            files.append((rel, full))
    files.sort()
    return files


def main():
    token = os.environ.get("GH_TOKEN", "").strip()
    if not token:
        token = input("Cole o token do GitHub e aperte Enter: ").strip()
    if not token:
        fail("voce nao colou nenhum token.")

    print("Conferindo token...")
    status, data = api("GET", "/user", token)
    if status == 401:
        fail("token invalido ou expirado. Gere outro em Settings > Developer settings > Tokens (classic), com o escopo 'repo'.")
    if status != 200:
        fail("nao consegui falar com o GitHub (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))
    print("Token OK: @%s" % data.get("login"))

    print("Conferindo repositorio %s/%s..." % (OWNER, REPO))
    status, data = api("GET", "/repos/%s/%s" % (OWNER, REPO), token)
    if status == 404:
        fail("repositorio nao encontrado (ou o token nao tem acesso a ele). Confere o link https://github.com/%s/%s" % (OWNER, REPO))
    if status != 200:
        fail("erro ao abrir o repositorio (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))
    perms = (data or {}).get("permissions") or {}
    if perms and not perms.get("push", False):
        fail("o token consegue ler o repo mas nao tem permissao de escrita (use um token classic com escopo 'repo', ou fine-grained com Contents: Read and write).")

    files = collect_files()
    print("Enviando %d arquivos..." % len(files))

    # GitHub refuses the Git Data API while the repository has no commits at all
    # ("409 Git Repository is empty"). Bootstrap it with one file via the Contents API.
    default_branch = (data or {}).get("default_branch") or "main"
    status, ref = api("GET", "/repos/%s/%s/git/ref/heads/%s" % (OWNER, REPO, default_branch), token)
    if status != 200:
        print("Repositorio vazio: criando o primeiro arquivo de inicializacao...")
        with open(os.path.join(ROOT, "README.md"), "rb") as f:
            readme_b64 = base64.b64encode(f.read()).decode("ascii")
        status, data = api("PUT", "/repos/%s/%s/contents/README.md" % (OWNER, REPO), token, {
            "message": "init",
            "content": readme_b64,
        })
        if status not in (200, 201):
            fail("nao consegui inicializar o repositorio (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))
        status, repo = api("GET", "/repos/%s/%s" % (OWNER, REPO), token)
        default_branch = (repo or {}).get("default_branch") or default_branch
        status, ref = api("GET", "/repos/%s/%s/git/ref/heads/%s" % (OWNER, REPO, default_branch), token)
        if status != 200:
            fail("repositorio inicializado, mas nao achei o branch %s (HTTP %s: %s)" % (default_branch, status, (ref or {}).get("message", "?")))
    parent_sha = ref["object"]["sha"]

    tree = []
    for i, (rel, full) in enumerate(files, 1):
        with open(full, "rb") as f:
            content = base64.b64encode(f.read()).decode("ascii")
        status, data = api("POST", "/repos/%s/%s/git/blobs" % (OWNER, REPO), token, {
            "content": content,
            "encoding": "base64",
        })
        if status != 201:
            fail("falha ao enviar %s (HTTP %s: %s)" % (rel, status, (data or {}).get("message", "?")))
        tree.append({"path": rel, "mode": "100644", "type": "blob", "sha": data["sha"]})
        print("  [%d/%d] %s" % (i, len(files), rel))

    print("Montando o commit...")
    status, data = api("POST", "/repos/%s/%s/git/trees" % (OWNER, REPO), token, {"tree": tree})
    workflow_missing = False
    if status in (403, 404) and any(t["path"].startswith(".github/workflows/") for t in tree):
        # GitHub devolve 404 quando o token nao tem o escopo/permissao "workflow".
        # Envia o resto do projeto agora e deixa o aviso claro no final.
        print("Aviso: o token nao tem permissao de workflow; enviando o resto do projeto...")
        tree = [t for t in tree if not t["path"].startswith(".github/workflows/")]
        status, data = api("POST", "/repos/%s/%s/git/trees" % (OWNER, REPO), token, {"tree": tree})
        workflow_missing = True
    if status != 201:
        fail("falha ao montar a arvore (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))
    tree_sha = data["sha"]

    status, data = api("POST", "/repos/%s/%s/git/commits" % (OWNER, REPO), token, {
        "message": "PS4 Manager v2.00: cheats + arquivos + PKG + FTP/servidor web + extras",
        "tree": tree_sha,
        "parents": [parent_sha],
    })
    if status != 201:
        fail("falha ao criar o commit (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))
    commit_sha = data["sha"]

    print("Atualizando o branch %s..." % default_branch)
    status, data = api("PATCH", "/repos/%s/%s/git/refs/heads/%s" % (OWNER, REPO, default_branch), token, {
        "sha": commit_sha,
        "force": True,
    })
    if status not in (200, 201):
        fail("falha ao atualizar o branch (HTTP %s: %s)" % (status, (data or {}).get("message", "?")))

    if workflow_missing:
        print("\nQuase pronto: os arquivos foram enviados, mas FALTA o workflow do build.")
        print("O token que voce usou nao tem permissao para criar arquivos em .github/workflows.")
        print("")
        print("Opcao 1 (recomendada): crie um token classic marcando 'repo' E 'workflow',")
        print("e rode o script de novo: python3 tools/push_to_github.py")
        print("")
        print("Opcao 2 (sem token novo): no site do repo, clique em Add file > Create new file,")
        print("digite o nome .github/workflows/build.yml, cole o texto abaixo e clique em Commit:")
        print("-" * 60)
        with open(os.path.join(ROOT, ".github", "workflows", "build.yml"), "r", encoding="utf-8") as f:
            print(f.read().rstrip())
        print("-" * 60)
    else:
        print("\nPRONTO! Arquivos enviados pro GitHub.")
        print("Veja o build em: https://github.com/%s/%s/actions" % (OWNER, REPO))
        print("Quando ficar verde, baixe o .pkg na release v2.00 ou no artefato 'ps4-manager-pkg'.")


if __name__ == "__main__":
    main()
