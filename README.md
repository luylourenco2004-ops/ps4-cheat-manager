# PS4 Manager (PS4 / GoldHEN)

Homebrew PKG para PS4 (OpenOrbis Toolchain) que reúne num app só:

- **Cheats** — instala/remove pacotes de cheat prontos do
  [GoldHEN Cheat Repository](https://github.com/GoldHEN/GoldHEN_Cheat_Repository) em
  `/data/GoldHEN/cheats/json/` (JSON) e `/data/GoldHEN/cheats/mc4/` (MC4).
- **Arquivos** — gerenciador de arquivos: navega em `/data`, `/user`, pendrive (`/mnt/usb0`,
  `/mnt/usb1`), HD externo (`/mnt/ext0`) e raiz; copia, move (recortar/colar), renomeia,
  apaga (com confirmação), cria pasta, mostra propriedades e espaço livre. Tem teclado na
  tela (funciona só com o controle).
- **Instalar PKG** — procura `.pkg` em `/data/pkg`, `/user/data/pkg`, `/data/upload` e no
  pendrive; instala direto (`sceAppInstUtilAppInstallPkg`), copia para `/data/pkg` ou apaga.
- **Rede / FTP** — mostra o IP do PS4 e os dados do FTP embutido do GoldHEN (porta **2121**,
  usuário `anonymous`, sem senha) e liga um **servidor web de upload** na porta **8080**:
  abra `http://IP_DO_PS4:8080` no navegador do celular/PC e envie arquivos sem instalar nada.
  Os arquivos vão para `/data/upload`.
- **Extras** — Info do sistema (firmware, usuário, IP, espaço livre, cheats), Relógio (digital
  + analógico), Teste de controle (botões, analógicos, luz e vibração), DVD quicando, Teste de
  cores, Notificação de teste, Cara ou coroa e Sobre.

## Controles

**Menu principal:** Setas navegam, **X** abre, **Options** sai do app.

| Tela | Controles |
|------|-----------|
| Cheats | Setas: navegar · **X**: instalar · **Quadrado**: remover · **O**: voltar |
| Arquivos | **X**: abrir pasta / propriedades · **Triângulo**: menu de ações (copiar, recortar, colar, renomear, apagar, nova pasta, propriedades) · **Quadrado**: colar · **O**: voltar |
| Instalar PKG | **X**: instalar · **Triângulo**: copiar p/ `/data/pkg` · **Quadrado**: apagar · **O**: voltar |
| Rede / FTP | **X**: ligar/desligar servidor web · **O**: voltar |
| Teclado na tela | Setas: escolher letra · **X**: digitar · **Quadrado**: apagar · **L2**: limpar · **Triângulo**: confirmar · **O**: cancelar |
| Extras | Setas: navegar · **X**: abrir · **O**: voltar |

## Pacotes de cheat incluídos (v2.00)

| Jogo | CUSA | Update | Formato |
|------|------|--------|---------|
| Red Dead Redemption | CUSA36843 | 01.04 | mc4 |
| Red Dead Redemption 2 | CUSA03041 | 01.29 (US) | json |
| Red Dead Redemption 2 | CUSA03041 | 01.32 (US) | json |

O jogo precisa estar **exatamente** na versão (update) da tabela: o GoldHEN casa o arquivo
pelo CUSA + versão do `param.sfo`. RDR2 1.00 (versão de disco, sem update) **não tem cheats**
no repositório — atualize o jogo para 1.29 ou 1.32 para usar os pacotes de RDR2. FIFA 15
CUSA00720 1.00 também não tem cheats no repositório.

Depois de instalar um pacote: abra o jogo e **segure Share** para abrir o Cheat Menu do
GoldHEN. Use somente offline / story mode. Cheat em modo online = ban.

Créditos dos cheats: **LMN** e **Masster_s9** (RDR1) e comunidade **PS4Trainer** (MC4), via
GoldHEN Cheat Repository (GPL-3.0).

## Como instalar no PS4

1. Com o GoldHEN carregado, baixe o `.pkg` em
   https://github.com/luylourenco2004-ops/ps4-cheat-manager/releases/latest e copie para a
   raiz de um pendrive (FAT32/exFAT) ou envie por FTP para `/data/pkg/`.
2. Abra **Debug Settings → Package Installer → Install PKG** e selecione o arquivo.
   (Se estiver reinstalando, apague a versão antiga antes.)
3. O app **PS4 Manager** aparece na tela inicial do PS4.

## Como compilar (GitHub Actions)

O build é feito na nuvem, sem precisar instalar toolchain no PC:

1. Suba este projeto para um repositório no GitHub (`python3 tools/push_to_github.py`).
2. A cada push (ou manualmente em **Actions → Build PKG → Run workflow**), o workflow
   `.github/workflows/build.yml` baixa o OpenOrbis PS4 Toolchain v0.5.4 e executa `make`.
3. O `.pkg` (`IV0000-BREW00420_00-CHEATMANAGER0000.pkg`) fica no artefato
   **ps4-manager-pkg** e também é publicado automaticamente na Release **v2.00**.

## Estrutura

```
src/main.cpp             menu principal (home) e loop do app
src/app.h                declaracoes compartilhadas
src/ui.cpp               cores, desenho de texto, input, teclado na tela, dialogos
src/fsutil.cpp           operacoes de arquivo (listar, copiar, mover, apagar, espaco)
src/cheat_screen.cpp     tela de cheats (instalar/remover pacotes embutidos)
src/file_screen.cpp      gerenciador de arquivos
src/pkg_screen.cpp       instalador de PKG
src/net_screen.cpp       tela de rede: FTP do GoldHEN + servidor web de upload (porta 8080)
src/extras_screen.cpp    info, relogio, teste de controle, DVD, cores, moeda, sobre
src/graphics.*           framebuffer 2D via SceVideoOut (base: sample graphics do OpenOrbis)
src/cheats.h             cheats embutidos (gerado por tools/gen_cheats.py)
src/font8x8_basic.h      fonte bitmap 8x8 (Daniel Hepper, dominio publico)
cheats/*.json|*.mc4      copia dos cheats usados para gerar src/cheats.h
sce_module/              libc.prx e libSceFios2.prx (modulos obrigatorios do OpenOrbis)
sce_sys/                 icon0.png, right.sprx e param.sfo (gerado no build)
tools/                   gerador do header de cheats, icone e script de push
```

Para atualizar os cheats: troque/adicione arquivos em `cheats/`, ajuste a lista `PACKS` em
`tools/gen_cheats.py`, rode `python3 tools/gen_cheats.py` e faca commit do `src/cheats.h`.

## Observações técnicas

- Bibliotecas linkadas: `libc`, `libkernel`, `libc++`, `SceVideoOut`, `ScePad`,
  `SceUserService`, `SceNetCtl`, `SceAppInstUtil`, `SceRtc`, `libm`.
- O servidor web do app (porta 8080) só funciona enquanto a tela **Rede / FTP** estiver
  aberta; o FTP do GoldHEN (porta 2121) continua ativo enquanto o GoldHEN estiver carregado.
- O app não aplica cheats em tempo de execução e não modifica o sistema do PS4.

## Créditos

- OpenOrbis PS4 Toolchain
- GoldHEN / GoldHEN Cheat Repository e autores dos cheats
- Daniel Hepper (font8x8, domínio público)
- `sce_sys/about/right.sprx` e `sce_module/*.prx` obtidos dos samples do OpenOrbis PS4 Toolchain
