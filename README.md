# Cheat Manager (PS4 / GoldHEN)

Homebrew PKG para PS4 que instala pacotes de cheat prontos do
[GoldHEN Cheat Repository](https://github.com/GoldHEN/GoldHEN_Cheat_Repository) nas pastas
`/data/GoldHEN/cheats/json/` (formato JSON) e `/data/GoldHEN/cheats/mc4/` (formato MC4).

O app **não** aplica cheat em tempo de execução (isso é feito pelo próprio GoldHEN).
Ele só deixa os arquivos no lugar certo, com um menu simples:

- **Setas** — navegar
- **X** — instalar o pacote selecionado
- **Quadrado** — remover o pacote selecionado
- **Options** — sair

Depois de instalar: abra o jogo (versão/CUSA correspondente) e **segure Share** para abrir o
Cheat Menu do GoldHEN.

## Pacotes incluídos (v1.00)

| Jogo | CUSA | Update | Formato |
|------|------|--------|---------|
| Red Dead Redemption | CUSA36843 | 01.04 | mc4 |
| Red Dead Redemption 2 | CUSA03041 | 01.29 (US) | json |
| Red Dead Redemption 2 | CUSA03041 | 01.32 (US) | json |

O jogo precisa estar **exatamente** na versão (update) da tabela: o GoldHEN casa o arquivo
pelo CUSA + versão do `param.sfo`. RDR2 1.00 (versão de disco, sem update) **não tem cheats**
no repositório — atualize o jogo para 1.29 ou 1.32 para usar os pacotes de RDR2.

Créditos dos cheats: **LMN** e **Masster_s9** (RDR1) e comunidade **PS4Trainer** (MC4), via
GoldHEN Cheat Repository (GPL-3.0). Use somente offline / story mode. Cheat em modo online = ban.

## Como compilar (GitHub Actions)

O build é feito na nuvem, sem precisar instalar toolchain no PC:

1. Suba este projeto para um repositório no GitHub.
2. A cada push (ou manualmente em **Actions → Build PKG → Run workflow**), o workflow
   `.github/workflows/build.yml` roda o OpenOrbis PS4 Toolchain v0.5.4 e executa `make`.
3. Baixe o artefato **cheat-manager-pkg** na página da execução; dentro do zip está o
   `.pkg` (`IV0000-BREW00420_00-CHEATMANAGER0000.pkg`).

## Como instalar no PS4

1. Com o GoldHEN carregado, copie o `.pkg` para a raiz de um pendrive (FAT32/exFAT) ou
   envie por FTP para `/data/pkg/`.
2. Abra **Debug Settings → Package Installer → Install PKG** e selecione o arquivo.
3. O app **Cheat Manager** aparece na tela inicial do PS4.

## Estrutura

```
src/main.cpp          menu, input e instalação dos cheats
src/graphics.*        framebuffer 2D via SceVideoOut (base: sample graphics do OpenOrbis)
src/cheats.h          cheats embutidos (gerado por tools/gen_cheats.py)
src/font8x8_basic.h   fonte bitmap 8x8 (Daniel Hepper, domínio público)
cheats/*.json|*.mc4   cópia dos cheats usados para gerar src/cheats.h
sce_module/           libc.prx e libSceFios2.prx (módulos obrigatórios do OpenOrbis)
sce_sys/              icon0.png, right.sprx e param.sfo (gerado no build)
tools/                gerador do header de cheats e do ícone
```

Para atualizar os cheats: troque/adicione arquivos em `cheats/`, ajuste a lista `PACKS` em
`tools/gen_cheats.py`, rode `python3 tools/gen_cheats.py` e faça commit do `src/cheats.h`.

## Créditos

- OpenOrbis PS4 Toolchain
- GoldHEN / GoldHEN Cheat Repository e autores dos cheats
- Daniel Hepper (font8x8, domínio público)
- `sce_sys/about/right.sprx` e `sce_module/*.prx` obtidos dos samples do OpenOrbis PS4 Toolchain
