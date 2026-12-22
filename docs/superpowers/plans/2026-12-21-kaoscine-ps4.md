# KaosCine PS4 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fork do PS4 Cast que vira o app homebrew `KaosCine` para PS4 13.52/GoldHEN: seletor de dois modos, cinema com addons Stremio (catálogos, busca, detalhes, streams diretos, player com HUD) e TV ao Vivo, mantendo o PS4 Cast como modo separado, empacotado como `dist/KaosCine_PS4_13.52.pkg` por CI.

**Architecture:** Camada nova sobre o renderer `gfx.c`/`ui.c` e a engine de player existentes: lógica pura em `kc_core.c`/`kc_json.c` (testável no host), store + worker de rede em `kc_addons.c`, cache de pôsteres em `posters.c`, teclado na tela em `ime.c`, telas em `ui_kaoscine.c`; `main.c` ganha `AppMode` (`MODE_CHOOSE`, `MODE_CINEMA`, `MODE_CAST`) e `PLAYBACK_CINEMA`.

**Tech Stack:** C (gnu11), OpenOrbis v0.5.4, `gfx.c`/`ui.c`, BearSSL via `aseg_fetch_opts`, `stb_image.h`, cJSON 1.7.18 vendorizado (MIT), FFmpeg 6.1.6 + `sceVideodec2` (já no fork), GitHub Actions Ubuntu 24.04 + macOS 14.

**Spec:** `docs/superpowers/specs/2026-12-21-kaoscine-ps4-design.md` (mockups de referência em `docs/superpowers/specs/mockups/*.png`).

## Global Constraints

- Alvo: PS4 13.52 com GoldHEN 2.4b18.11+. Identidade do pacote: `TITLE=KaosCine`, `VERSION=01.00`, `TITLE_ID=KCPS00001`, `CONTENT_ID=IV0000-KCPS00001_00-KAOSCINE00000001`, `SYSTEM_VER=0x05050000`, saída `dist/KaosCine_PS4_13.52.pkg`.
- Render só com `gfx.c` + `ui.c` (framebuffer 1920x1080). Proibido SDL2, OpenGL ES, ImGui, libcurl, mbedTLS, `sceAvPlayer`.
- Player: só `player_play_async(spec)` e a engine FFmpeg + `sceVideodec2` existente.
- Dados do KaosCine só em `/data/kaoscine/`: `addons.json`, `manifests/<fnv64>.json`, `cache/<fnv64>.img`. Nunca gravar em `/data/ps4cast_*` (canais/EPG/favoritos legados continuam lidos/gravados pelo código existente).
- Addons: até 16; JSON máx. 2 MB; timeout 20 s; `tls_set_verify(0)` durante o fetch e restaura o valor anterior; só links `http://`/`https://`; ignora `infoHash`, `magnet:`, `externalUrl`, `behaviorHints.proxyHeaders`.
- Addon privado (build privado): URL do manifest privado só em `app/src/kc_private_addons.h` (gitignored no repo público, rastreado só no repo privado `DriNGK-777/KaosCine-PS4-private`). Nunca gravar a URL/token em plano, design, README, commit, log, toast ou UI; UI mostra só o host via `kc_url_host`. PKG privado = `dist/KaosCine_PS4_13.52_private.pkg`, gerado só no repo privado.
- Código: C gnu11, `-Wall -Wextra`; CI compila com `WERROR=1`. `kc_core.c` e `kc_json.c` são puros (sem includes `orbis/*`; só `kc_model.h`, `kc_core.h`, `kc_json.h`, `cJSON.h` e libc).
- Textos de UI do KaosCine em português; o modo PS4 Cast mantém os textos em inglês como hoje.
- Tema: `KC_BG=#0B0B0E`, `KC_CARD=#16161D`, `KC_ACCENT=#E50914`; layout segue os PNGs em `docs/superpowers/specs/mockups/` adaptado ao `gfx.c` (sem sombras/blur).
- Nada de torrent/P2P. Sem paginação na v1 (primeira resposta de catálogo).
- Verificação: esta máquina (Windows) não tem `cc`/`make`; a verdade é o CI (`gh run watch -R DriNGK-777/KaosCine-PS4`) e, quando houver compilador, `make -C tests/host test`. Não iniciar tarefa seguinte com CI vermelho.
- Commits pequenos e descritivos direto em `main` do fork `DriNGK-777/KaosCine-PS4` (remote `kaos`), push após cada tarefa.

## Review Focus

1. **JSON válido com forma errada ou página HTML de erro** (`{"metas":"oops"}`, `{}`, `<html>…`): deve virar erro/estado vazio na UI, nunca crash nem "carregando" eterno. Teste em `kc_catalog_parse`/`kc_manifest_parse`/`kc_streams_parse` (Task 4) e ramo `!ok` na UI (Tasks 11–14).
2. **URLs de stream fora do padrão** (`HTTP://X/Y`, `https://` sem host, espaço no começo, `magnet:`, `infoHash`, `externalUrl` sem `url`): só `http(s)://` com host e sem espaços passa. Teste em `kc_is_direct_url`/`kc_streams_parse` (Tasks 3, 4).
3. **Corpo enorme ou truncado** (> 2 MB ou corte no meio do JSON): parse devolve erro e a UI mostra falha; `kc_net_fetch` rejeita `len > 2 MB`. Teste de JSON truncado em `kc_manifest_parse`/`kc_catalog_parse`/`kc_meta_parse`/`kc_streams_parse` (Task 4) e guarda de tamanho em `kc_net_fetch` (Task 5).
4. **Busca/gênero com UTF-8 e símbolos** (`Ação & Cia`, espaço, `+`, `/`) e id de episódio com `:` (`tt9:1:2`): extra é codificado uma vez (`%20`, `%26`…), id de stream vai literal. Teste em `kc_url_encode`/`kc_extra_build`/`kc_episode_id`/`kc_catalog_url` (Task 3).
5. **Dados ausentes ou corrompidos** (manifest sem `catalogs`, série sem `videos[]`, item sem pôster/sinopse, `addons.json` inválido): estados vazios, fallback "Buscar streams" e lista vazia sem travar. Testes em `kc_json`/`kc_addons_text_parse` (Task 4).
6. **Addon privado**: URL/token nunca em arquivo rastreado do repo público, log, toast ou UI; a aba Addons mostra só o host (`kc_url_host`). O PKG privado só é gerado no repo privado `KaosCine-PS4-private`. Conferir em `test_kc_core` (Task 15) e nas buscas finais (Task 16).

---

## File Structure

Criar em `app/src/`:

- `cJSON.c`, `cJSON.h`, `cJSON.LICENSE` — cJSON 1.7.18 vendorizado (MIT).
- `kc_model.h` — structs, limites e caminhos `/data/kaoscine/*` compartilhados.
- `kc_core.c/.h` — lógica pura: FNV-1a 64, base de manifest, join/encode de URL, extra, URL de catálogo, id de episódio, filtro de URL direta, caminhos de cache, vítimas de poda, texto (`KcText`), grade, analógico (`KcStickRepeat`).
- `kc_json.c/.h` — parse/build JSON: manifest, catálogo, meta+vídeos, streams, `addons.json`.
- `kc_addons.c/.h` — store em `/data/kaoscine`, cache de manifests, worker de rede (fila de lotes, latest-wins), respostas por polling.
- `posters.c/.h` — cache em disco + LRU em memória + worker de pôsteres.
- `ime.c/.h` — teclado na tela do KaosCine (+ IME nativo opcional atrás de `IME_NATIVE=1`).
- `kc_theme.h` — paleta KaosCine.
- `ui_kaoscine.c/.h` — seletor de modo, menu do PS4 Cast, shell do cinema, abas, grade, detalhes, streams, busca, addons, HUD e tela de conexão.
- `kc_private_addons.h` — **só no repo privado** (gitignored no público): `KC_PRIVATE_ADDONS[]` com a URL do manifest privado.

Modificar:

- `app/Makefile` — identidade do pacote; `IME_NATIVE=1` opcional.
- `app/sce_sys/icon0.svg`, `app/sce_sys/icon0.png` — ícone KaosCine 512x512.
- `app/src/main.c` — `AppMode`, `PLAYBACK_CINEMA`, loop, HUD/controles do cinema, analógico no `PadState`, remoção do home legado (HomeMode/Cast-LiveTV).
- `build.sh`, `scripts/fetch-toolchain.sh`, `portlibs/fetch.sh`, `portlibs/build-bearssl.sh`, `portlibs/build-ffmpeg-616.sh`, `.github/workflows/build.yml`.
- `tests/host/Makefile` + `tests/host/test_kc_core.c`, `tests/host/test_kc_json.c`.
- `README.md`, `docs/kaoscine-ps4-teste.md`.
- `.gitignore` — `app/src/kc_private_addons.h`.

Convenção de verificação: comandos `make -C tests/host test` e `./build.sh WERROR=1` rodam em Linux/macOS/CI. Nesta máquina Windows, "Verificar no CI" = `git push kaos main` e `gh run list -R DriNGK-777/KaosCine-PS4 -L 1` / `gh run watch -R DriNGK-777/KaosCine-PS4 <run-id>` até `pkg-linux` e `pkg` verdes.

---

### Task 1: Fork, identidade do pacote e saída `dist/`

**Files:**
- Modify: `app/Makefile:1-8`, `app/Makefile:109`, `build.sh:8-24`, `build.sh:60-68`
- Modify: `app/sce_sys/icon0.svg` (reescrever), `app/sce_sys/icon0.png` (regenerar 512x512)
- Commit: `docs/superpowers/` (spec, mockups, plano)

**Interfaces:**
- Consumes: nada.
- Produces: repo remoto `DriNGK-777/KaosCine-PS4` com remote `kaos`; pacote com `TITLE=KaosCine`, `VERSION=01.00`, `TITLE_ID=KCPS00001`, `CONTENT_ID=IV0000-KCPS00001_00-KAOSCINE00000001`, `SYSTEM_VER=0x05050000`; `dist/KaosCine_PS4_13.52.pkg`.

- [ ] **Step 1: Commit do design, mockups e plano**

```bash
git add docs/superpowers && git commit -m "docs: KaosCine design, mockups and implementation plan"
```

- [ ] **Step 2: Criar fork, renomear e apontar o remote**

```bash
gh repo fork darkwitchblade/ps4-cast --clone=false --remote=false
gh repo rename KaosCine-PS4 -R DriNGK-777/ps4-cast --yes
git remote add kaos https://github.com/DriNGK-777/KaosCine-PS4.git
git push -u kaos main
```

Verificar: `gh repo view DriNGK-777/KaosCine-PS4 --json name,parent` mostra `"name":"KaosCine-PS4"` e parent `darkwitchblade/ps4-cast`.

- [ ] **Step 3: Identidade no `app/Makefile`**

Trocar as 4 linhas do topo:

```make
VERSION     := 01.00
TITLE       := KaosCine
TITLE_ID    := KCPS00001
CONTENT_ID  := IV0000-KCPS00001_00-KAOSCINE00000001
```

E a linha do `SYSTEM_VER` (linha 109) para:

```make
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0x05050000
```

- [ ] **Step 4: Ícone KaosCine**

Reescrever `app/sce_sys/icon0.svg` (512x512): fundo `#0B0B0E`, marca de filme/play em `#E50914` (retângulo arredondado com triângulo de play branco ou duas faixas de filme), wordmark "KAOS" branco + "CINE" `#E50914`. Renderizar para `app/sce_sys/icon0.png` 512x512 (ex.: Playwright/Chromium com viewport 512x512 e `omitBackground:false`, ou `rsvg-convert -w 512 -h 512`). Conferir dimensões: `file app/sce_sys/icon0.png` → `512 x 512`.

- [ ] **Step 5: `build.sh` com identidade e toolchain sobrescrevível**

Em `build.sh`:
- Linha 8: `export OO_PS4_TOOLCHAIN="${OO_PS4_TOOLCHAIN:-$HERE/oo/OpenOrbis/PS4Toolchain}"`.
- Bloco do alias `create-fself` (linhas 21-24): só rodar quando `[ "$(uname -s)" = "Darwin" ]`.
- Linhas 60-61: `OUT="KaosCine_PS4_13.52.pkg"` (sem `VER=`).

- [ ] **Step 6: Commit e push**

```bash
git add app/Makefile app/sce_sys/icon0.svg app/sce_sys/icon0.png build.sh
git commit -m "feat: KaosCine package identity and dist output"
git push kaos main
```

---

### Task 2: CI Linux (Ubuntu 24.04) gerando o `.pkg`

**Files:**
- Modify: `scripts/fetch-toolchain.sh:17`, `portlibs/fetch.sh:17`, `portlibs/build-bearssl.sh:12,27`, `portlibs/build-ffmpeg-616.sh:14-16,74`
- Modify: `.github/workflows/build.yml` (manter job `pkg` macOS; adicionar job `pkg-linux`)

**Interfaces:**
- Consumes: Task 1 (`dist/KaosCine_PS4_13.52.pkg`, `OO_PS4_TOOLCHAIN`).
- Produces: job `pkg-linux` verde em `ubuntu-24.04` com artefato `KaosCine-pkg` contendo `dist/KaosCine_PS4_13.52.pkg`.

- [ ] **Step 1: Helper de SHA-256 portável**

Em `scripts/fetch-toolchain.sh` e `portlibs/fetch.sh`, trocar `shasum -a 256 "$X" | awk '{print $1}'` por:

```bash
sha256_of() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | awk '{print $1}'; else shasum -a 256 "$1" | awk '{print $1}'; fi; }
```

e usar `got="$(sha256_of "$TARBALL")"` / `got="$(sha256_of "$out")"`.

- [ ] **Step 2: Detectar LLVM/LLD por sistema**

Em `portlibs/build-bearssl.sh`, substituir `LLVM="/opt/homebrew/opt/llvm/bin"` por:

```bash
if [ "$(uname -s)" = "Darwin" ]; then LLVM="/opt/homebrew/opt/llvm/bin"; else LLVM="$(dirname "$(command -v clang)")"; fi
AR="$LLVM/llvm-ar"; [ -x "$AR" ] || AR="llvm-ar"
```

e usar `"$AR" rcs ...`.

Em `portlibs/build-ffmpeg-616.sh`, substituir as linhas 14-16 por:

```bash
if [ "$(uname -s)" = "Darwin" ]; then
    LLVM="/opt/homebrew/opt/llvm/bin"; LLD="/opt/homebrew/opt/lld/bin"; JOBS="$(sysctl -n hw.ncpu)"
else
    LLVM="$(dirname "$(command -v clang)")"; LLD="$(dirname "$(command -v ld.lld)")"; JOBS="$(nproc)"
fi
export PATH="$LLD:$LLVM:$PATH"
```

e `make -j"$(sysctl -n hw.ncpu)"` → `make -j"$JOBS"`.

- [ ] **Step 3: Job Linux no workflow**

Em `.github/workflows/build.yml`, manter o job `pkg` (macOS) e adicionar:

```yaml
  pkg-linux:
    runs-on: ubuntu-24.04
    timeout-minutes: 90
    steps:
      - uses: actions/checkout@v4
      - name: Install toolchain deps
        run: sudo apt-get update && sudo apt-get install -y clang lld nasm python3 curl xz-utils build-essential
      - name: Fetch OpenOrbis toolchain
        run: scripts/fetch-toolchain.sh
      - name: Restore portlibs sources
        uses: actions/cache@v4
        with: { path: portlibs/src, key: portlibs-src-v1 }
      - name: Fetch portlibs sources
        run: ./portlibs/fetch.sh
      - name: Restore built portlibs
        uses: actions/cache@v4
        with:
          path: |
            portlibs/bearssl
            portlibs/ffmpeg
          key: portlibs-build-${{ runner.os }}-${{ hashFiles('portlibs/build-*.sh', 'portlibs/src/*.tar.*') }}
      - name: Build BearSSL
        run: ./portlibs/build-bearssl.sh
      - name: Build FFmpeg
        run: ./portlibs/build-ffmpeg-616.sh
      - name: Run host unit tests
        run: make -C tests/host test
      - name: Build KaosCine pkg
        run: ./build.sh WERROR=1
      - name: Upload pkg artifact
        uses: actions/upload-artifact@v4
        with: { name: KaosCine-pkg, path: dist/KaosCine_PS4_13.52.pkg, if-no-files-found: error }
```

No job macOS existente, trocar `name: PS4-Cast-pkg` por `name: KaosCine-pkg-macos`.

- [ ] **Step 4: Commit, push e acompanhar o CI**

```bash
git add scripts/fetch-toolchain.sh portlibs/fetch.sh portlibs/build-bearssl.sh portlibs/build-ffmpeg-616.sh .github/workflows/build.yml
git commit -m "ci: build KaosCine pkg on Ubuntu 24.04"
git push kaos main
gh run list -R DriNGK-777/KaosCine-PS4 -L 3
gh run watch -R DriNGK-777/KaosCine-PS4 <run-id>
```

Esperado: `pkg-linux` verde; `gh run download -R DriNGK-777/KaosCine-PS4 <run-id> -n KaosCine-pkg -D /tmp/kc-art` baixa `KaosCine_PS4_13.52.pkg`. Se `PkgTool.Core` Linux falhar por runtime, cair para o contêiner `mcr.microsoft.com/dotnet/runtime:3.1-buster-slim` (como no `build.sh` macOS) ou para o job macOS, e registrar a decisão no README (Task 15).

---

### Task 3: cJSON vendorizado + `kc_core` (lógica pura) + testes host

**Files:**
- Create: `app/src/cJSON.c`, `app/src/cJSON.h`, `app/src/cJSON.LICENSE`
- Create: `app/src/kc_model.h`, `app/src/kc_core.h`, `app/src/kc_core.c`
- Test: `tests/host/test_kc_core.c`; Modify: `tests/host/Makefile:9` (TESTS) e regra `test_kc_core`

**Interfaces:**
- Consumes: nada.
- Produces (em `kc_model.h`): `KC_MAX_ADDONS 16`, `KC_MAX_CATALOGS 32`, `KC_MAX_METAS 200`, `KC_MAX_VIDEOS 400`, `KC_MAX_STREAMS 64`, `KC_MAX_GENRES 8`, `KC_MAX_RESOURCES 8`, `KC_MAX_IDPREFIX 8`, `KC_URL_MAX 512`, `KC_NAME_MAX 96`, `KC_VER_MAX 32`, `KC_ID_MAX 128`, `KC_TYPE_MOVIE (1u<<0)`, `KC_TYPE_SERIES (1u<<1)`, `KC_TYPE_TV (1u<<2)`, `KC_DATA_DIR "/data/kaoscine"`, `KC_ADDONS_PATH "/data/kaoscine/addons.json"`, `KC_MANIFEST_DIR "/data/kaoscine/manifests"`, `KC_CACHE_DIR "/data/kaoscine/cache"`, e as structs `kc_addon_t {char url[512]; char base[512]; char name[96]; char version[32]; int enabled;}`, `kc_extra_t {char name[24]; char options[8][48]; int noptions; int isRequired;}`, `kc_catalog_t {char type[16]; char id[64]; char name[96]; kc_extra_t extra[4]; int nextra;}`, `kc_resource_t {char name[16]; uint32_t types; char idPrefixes[8][32]; int nidPrefixes;}`, `kc_manifest_t {char id[64]; char name[96]; char version[32]; char base[512]; kc_resource_t resources[8]; int nresources; kc_catalog_t catalogs[32]; int ncatalogs; uint32_t types; char idPrefixes[8][32]; int nidPrefixes;}`, `kc_meta_t {char id[128]; char type[16]; char name[160]; char poster[512]; char background[512]; char description[1024]; char releaseInfo[32]; char genres[8][40]; int ngenres; float imdbRating; char runtime[32];}`, `kc_video_t {char id[128]; int season, episode; char title[128]; char thumbnail[512];}`, `kc_meta_detail_t {kc_meta_t meta; kc_video_t videos[400]; int nvideos;}`, `kc_stream_t {char name[96]; char title[128]; char description[160]; char url[512]; int addonIdx;}`.
- Produces (em `kc_core.h`): `uint64_t kc_fnv64(const char *s);` `int kc_manifest_base(const char *url, char *out, int cap);` `int kc_url_join(const char *base, const char *path, char *out, int cap);` `int kc_url_encode(const char *in, char *out, int cap);` `int kc_extra_build(const char *search, const char *genre, int skip, char *out, int cap);` `int kc_catalog_url(const char *base, const char *type, const char *id, const char *extra, char *out, int cap);` `int kc_episode_id(const char *seriesId, int season, int episode, char *out, int cap);` `int kc_is_direct_url(const char *url);` `int kc_cache_path(const char *url, char *out, int cap);` `int kc_manifest_path(const char *url, char *out, int cap);` `int kc_cache_victims(const uint64_t *mtimes, const uint8_t *used, int n, int limit, int *victims, int maxVictims);` `#define KC_TEXT_MAX 512` `typedef struct { char buf[KC_TEXT_MAX]; int len; int cap; } KcText;` `void kc_text_init(KcText *t, int cap, const char *initial);` `int kc_text_insert(KcText *t, const char *utf8);` `int kc_text_backspace(KcText *t);` `void kc_grid_move(int *col, int *row, int dx, int dy, int cols, int count);` `int kc_grid_window(int row, int scrollRow, int rowsVisible);` `#define KC_DIR_LEFT 1 / KC_DIR_RIGHT 2 / KC_DIR_UP 4 / KC_DIR_DOWN 8` `typedef struct { int active, dx, dy; uint64_t nextAt; } KcStickRepeat;` `int kc_stick_repeat(KcStickRepeat *s, int x, int y, uint64_t nowUs);`

- [ ] **Step 1: Vendorizar cJSON 1.7.18**

```bash
curl -fsSL -o app/src/cJSON.c https://raw.githubusercontent.com/DaveGamble/cJSON/v1.7.18/cJSON.c
curl -fsSL -o app/src/cJSON.h https://raw.githubusercontent.com/DaveGamble/cJSON/v1.7.18/cJSON.h
curl -fsSL -o app/src/cJSON.LICENSE https://raw.githubusercontent.com/DaveGamble/cJSON/v1.7.18/LICENSE
```

- [ ] **Step 2: Criar `kc_model.h` com as structs/limites/caminhos acima**

- [ ] **Step 3: Escrever o teste que falha (`tests/host/test_kc_core.c`)**

```c
// Host tests for KaosCine pure core logic (app/src/kc_core.c).
#include "../../app/src/kc_core.h"
#include "../../app/src/kc_model.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void) {
    char out[600], p1[128], p2[128];

    CHECK(kc_fnv64("") == 0xcbf29ce484222325ull);
    CHECK(kc_fnv64("a") == 0xaf63dc4c8601ec8cull);
    CHECK(kc_fnv64("foobar") == 0x85944171f73967e8ull);

    CHECK(kc_manifest_base("https://host/manifest.json", out, sizeof out) == 0 && strcmp(out, "https://host") == 0);
    CHECK(kc_manifest_base("http://h:7000/addon/manifest.json?t=1", out, sizeof out) == 0 && strcmp(out, "http://h:7000/addon") == 0);
    CHECK(kc_manifest_base("https://host/x.json", out, sizeof out) == -1);
    CHECK(kc_manifest_base("ftp://host/manifest.json", out, sizeof out) == -1);
    CHECK(kc_manifest_base("https://host/manifest.json", out, 10) == -1);

    CHECK(kc_url_join("https://h/addon", "/catalog/movie/top.json", out, sizeof out) == 0 && strcmp(out, "https://h/addon/catalog/movie/top.json") == 0);
    CHECK(kc_url_join("https://h/addon/", "meta/movie/tt1.json", out, sizeof out) == 0 && strcmp(out, "https://h/addon/meta/movie/tt1.json") == 0);
    CHECK(kc_url_join("", "x", out, sizeof out) == -1);
    CHECK(kc_url_join("https://h", "", out, sizeof out) == -1);
    CHECK(kc_url_join("https://h", "/catalog/movie/top.json", out, 12) == -1);

    CHECK(kc_url_encode("a b&c/d", out, sizeof out) == 0 && strcmp(out, "a%20b%26c%2Fd") == 0);
    CHECK(kc_url_encode("A\xC3\xA7\xC3\xA3o_1-2.~", out, sizeof out) == 0 && strcmp(out, "A%C3%A7%C3%A3o_1-2.~") == 0);
    CHECK(kc_url_encode("abc", out, 3) == -1);

    CHECK(kc_extra_build("cidade de vidro", NULL, 0, out, sizeof out) == 0 && strcmp(out, "search=cidade%20de%20vidro") == 0);
    CHECK(kc_extra_build("", "A\xC3\xA7\xC3\xA3o", 100, out, sizeof out) == 0 && strcmp(out, "genre=A%C3%A7%C3%A3o&skip=100") == 0);
    CHECK(kc_extra_build(NULL, NULL, 0, out, sizeof out) == 0 && out[0] == '\0');
    CHECK(kc_catalog_url("https://h", "movie", "top", "", out, sizeof out) == 0 && strcmp(out, "https://h/catalog/movie/top.json") == 0);
    CHECK(kc_catalog_url("https://h", "movie", "top", "search=x", out, sizeof out) == 0 && strcmp(out, "https://h/catalog/movie/top/search=x.json") == 0);

    CHECK(kc_episode_id("tt123", 1, 2, out, sizeof out) == 0 && strcmp(out, "tt123:1:2") == 0);
    CHECK(kc_episode_id("tt123", -1, 2, out, sizeof out) == -1);

    CHECK(kc_is_direct_url("http://x/y.mp4") == 1);
    CHECK(kc_is_direct_url("https://x/y.m3u8?t=1") == 1);
    CHECK(kc_is_direct_url("HTTP://X/Y") == 1);
    CHECK(kc_is_direct_url("https://") == 0);
    CHECK(kc_is_direct_url("https:// x/y") == 0);
    CHECK(kc_is_direct_url("magnet:?xt=urn:btih:abc") == 0);
    CHECK(kc_is_direct_url("ftp://x/y") == 0);
    CHECK(kc_is_direct_url("") == 0);
    CHECK(kc_is_direct_url(NULL) == 0);

    CHECK(kc_cache_path("https://img/x.jpg", p1, sizeof p1) == 0 && strncmp(p1, "/data/kaoscine/cache/", 22) == 0 && strcmp(p1 + strlen(p1) - 4, ".img") == 0);
    CHECK(kc_cache_path("https://img/y.jpg", p2, sizeof p2) == 0 && strcmp(p1, p2) != 0);
    CHECK(kc_manifest_path("https://h/manifest.json", p1, sizeof p1) == 0 && strncmp(p1, "/data/kaoscine/manifests/", 26) == 0 && strcmp(p1 + strlen(p1) - 5, ".json") == 0);

    { uint64_t mt[5] = {10, 50, 30, 40, 20}; uint8_t used[5] = {0,0,0,0,0}; int v[5] = {-1,-1,-1,-1,-1};
      uint8_t used2[5] = {1,0,0,0,0};
      CHECK(kc_cache_victims(mt, used, 5, 3, v, 5) == 2 && v[0] == 0 && v[1] == 4);
      CHECK(kc_cache_victims(mt, used2, 5, 3, v, 5) == 2 && v[0] == 4 && v[1] == 2);
      CHECK(kc_cache_victims(mt, used, 3, 3, v, 5) == 0); }

    { KcText t; kc_text_init(&t, 5, "A\xC3\xA7\xC3\xA3o");
      CHECK(strcmp(t.buf, "A\xC3\xA7\xC3\xA3") == 0 && t.len == 5);
      CHECK(kc_text_backspace(&t) == 1 && strcmp(t.buf, "A") == 0);
      CHECK(kc_text_insert(&t, "bcd") == 1 && strcmp(t.buf, "Abcd") == 0);
      CHECK(kc_text_insert(&t, "e") == 1 && strcmp(t.buf, "Abcde") == 0);
      CHECK(kc_text_insert(&t, "f") == 0 && strcmp(t.buf, "Abcde") == 0);
      kc_text_init(&t, 8, "");
      CHECK(kc_text_insert(&t, "A\xC3\xA7\xC3\xA3o") == 1 && strcmp(t.buf, "A\xC3\xA7\xC3\xA3o") == 0);
      CHECK(kc_text_backspace(&t) == 1 && strcmp(t.buf, "A\xC3\xA7") == 0); }

    { int c = 4, r = 0; kc_grid_move(&c, &r, 1, 0, 5, 12); CHECK(c == 4 && r == 0);
      kc_grid_move(&c, &r, 0, 1, 5, 12); CHECK(c == 4 && r == 1);
      kc_grid_move(&c, &r, 0, 1, 5, 12); CHECK(c == 1 && r == 2);
      kc_grid_move(&c, &r, 0, -1, 5, 12); CHECK(c == 1 && r == 1);
      c = 0; r = 0; kc_grid_move(&c, &r, -1, 0, 5, 12); CHECK(c == 0 && r == 0);
      kc_grid_move(&c, &r, 0, 1, 5, 0); CHECK(c == 0 && r == 0); }
    CHECK(kc_grid_window(0, 0, 2) == 0);
    CHECK(kc_grid_window(2, 0, 2) == 1);
    CHECK(kc_grid_window(1, 1, 2) == 1);
    CHECK(kc_grid_window(1, 0, 2) == 0);
    CHECK(kc_grid_window(3, 1, 2) == 2);

    { KcStickRepeat s; memset(&s, 0, sizeof s);
      CHECK(kc_stick_repeat(&s, 128, 128, 1000) == 0);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 349999) == 0);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 350000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 470000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 470001) == 0);
      CHECK(kc_stick_repeat(&s, 128, 128, 2000 + 500000) == 0);
      CHECK(kc_stick_repeat(&s, 200, 128, 3000) == KC_DIR_RIGHT);
      CHECK(kc_stick_repeat(&s, 128, 30, 4000) == KC_DIR_UP);
      CHECK(kc_stick_repeat(&s, 128, 220, 5000) == KC_DIR_DOWN);
      CHECK(kc_stick_repeat(&s, 40, 200, 6000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 100, 20, 7000) == KC_DIR_UP); }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("test_kc_core: ok\n");
    return 0;
}
```

- [ ] **Step 4: Adicionar `test_kc_core` ao `tests/host/Makefile` e rodar para ver falhar**

Acrescentar `test_kc_core` à lista `TESTS` e a regra:

```make
test_kc_core: test_kc_core.c $(SRC)/kc_core.c
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_kc_core.c $(SRC)/kc_core.c
```

Rodar: `make -C tests/host test_kc_core && ./tests/host/test_kc_core` (ou compilar direto). Esperado: falha de link `undefined reference to kc_fnv64`.

- [ ] **Step 5: Implementar `kc_core.c`/`kc_core.h`**

Regras fixadas:
- `kc_fnv64`: FNV-1a 64 padrão (offset `14695981039346656037ull`, primo `1099511628211ull`).
- `kc_manifest_base`: exige prefixo `http://` ou `https://` (case-insensitive); descarta `?…`/`#…`; exige sufixo `/manifest.json`; tira o sufixo; exige host não vazio; overflow → -1.
- `kc_url_join`: exige base `http(s)://` e path não vazio; normaliza uma barra entre base e path; overflow → -1.
- `kc_url_encode`: mantém `A-Za-z0-9-_.~`; resto vira `%XX` maiúsculo; overflow → -1.
- `kc_extra_build`: ordem `search`, `genre`, `skip` (só `skip > 0`); valores codificados; `out=""` quando tudo vazio.
- `kc_catalog_url`: `{base}/catalog/{type}/{id}.json` ou `{base}/catalog/{type}/{id}/{extra}.json`; `type`/`id` vazios → -1.
- `kc_episode_id`: `"%s:%d:%d"`; season < 0 ou episode < 0 → -1.
- `kc_is_direct_url`: `http://`/`https://` case-insensitive, host não vazio, nenhum espaço/controle.
- `kc_cache_path`/`kc_manifest_path`: `KC_CACHE_DIR "/%016llx.img"` e `KC_MANIFEST_DIR "/%016llx.json"` com `kc_fnv64(url)`.
- `kc_cache_victims`: se `n <= limit` → 0; senão seleciona `n - limit` índices com `used[i]==0`, do menor `mtimes` para o maior (empate: menor índice), grava em `victims` até `maxVictims`, devolve a quantidade.
- `kc_text_*`: `cap` é máximo de bytes (buffer `buf[cap+1]`); `init` copia só codepoints UTF-8 inteiros que cabem; `insert` acrescenta codepoints inteiros até encher (1 se mudou); `backspace` remove o último codepoint (pula bytes `10xxxxxx` e apaga o líder).
- `kc_grid_move`: índice = `row*cols + col`; esquerda/direita dentro da linha; cima/baixo só se a linha destino tiver itens, ajustando `col` ao último item da linha; `count == 0` ou `cols <= 0` → nada.
- `kc_grid_window`: `row < scrollRow` → `row`; `row >= scrollRow + rowsVisible` → `row - rowsVisible + 1`; senão mantém.
- `kc_stick_repeat`: limiar `|v-128| >= 64`; eixo dominante (empate → horizontal); `y < 128` = cima, `y > 128` = baixo; borda dispara na hora e arma `nextAt = now + 350000`; repetição a cada `120000`; soltar zera `active`.

- [ ] **Step 6: Rodar teste e ver passar**

Run: `make -C tests/host test_kc_core && ./tests/host/test_kc_core`
Expected: `test_kc_core: ok`

- [ ] **Step 7: Commit**

```bash
git add app/src/cJSON.c app/src/cJSON.h app/src/cJSON.LICENSE app/src/kc_model.h app/src/kc_core.c app/src/kc_core.h tests/host/test_kc_core.c tests/host/Makefile
git commit -m "feat: KaosCine pure core logic with host tests"
```

---

### Task 4: `kc_json` — parse/build JSON (manifest, catálogo, meta, streams, `addons.json`)

**Files:**
- Create: `app/src/kc_json.h`, `app/src/kc_json.c`
- Test: `tests/host/test_kc_json.c`; Modify: `tests/host/Makefile` (TESTS + regra `test_kc_json`)

**Interfaces:**
- Consumes: `kc_model.h`, `kc_core.h` (`kc_manifest_base`, `kc_is_direct_url`), cJSON.
- Produces (`kc_json.h`):
  - `int kc_manifest_parse(const char *json, int len, const char *url, kc_manifest_t *out);` (0 ok, -1 inválido)
  - `int kc_manifest_has(const kc_manifest_t *m, const char *resource, const char *type, const char *id);` (1/0)
  - `int kc_manifest_search_catalog(const kc_manifest_t *m, const char *type, char *catId, int cap);` (1 se achou)
  - `int kc_catalog_parse(const char *json, int len, kc_meta_t *out, int max, int *count);` (0 ok, -1 inválido)
  - `int kc_meta_parse(const char *json, int len, kc_meta_detail_t *out);` (0 ok, -1 inválido)
  - `int kc_streams_parse(const char *json, int len, int addonIdx, kc_stream_t *out, int max, int *count, int *ignored);` (0 ok, -1 inválido)
  - `int kc_addons_text_parse(const char *json, int len, kc_addon_t *out, int max, int *count);` (0 ok, -1 inválido)
  - `int kc_addons_text_build(const kc_addon_t *a, int n, char *out, int cap);` (bytes escritos >= 0, -1 overflow)

- [ ] **Step 1: Escrever o teste que falha (`tests/host/test_kc_json.c`)**

```c
// Host tests for KaosCine JSON parsing/building (app/src/kc_json.c + cJSON).
#include "../../app/src/kc_json.h"
#include "../../app/src/kc_model.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char *MANIFEST_OBJ =
  "{\"id\":\"org.cine.br\",\"name\":\"CineAddon BR\",\"version\":\"1.2.0\","
  "\"resources\":[\"catalog\",{\"name\":\"meta\",\"types\":[\"movie\",\"series\"],\"idPrefixes\":[\"tt\"]},{\"name\":\"stream\",\"types\":[\"movie\",\"series\"]}],"
  "\"types\":[\"movie\",\"series\"],"
  "\"catalogs\":[{\"type\":\"movie\",\"id\":\"top\",\"name\":\"Em alta\",\"extra\":[{\"name\":\"genre\",\"options\":[\"A\xC3\xA7\xC3\xA3o\",\"Drama\"]},{\"name\":\"search\",\"isRequired\":true},{\"name\":\"skip\"}]},"
  "{\"type\":\"series\",\"id\":\"series\",\"name\":\"S\xC3\xA9ries\"},{\"type\":\"movie\"}]}";

static const char *CATALOG =
  "{\"metas\":[{\"id\":\"tt1\",\"type\":\"movie\",\"name\":\"Horizonte Vermelho\",\"poster\":\"https://img/1.jpg\",\"background\":\"https://img/b.jpg\",\"description\":\"Sinopse\",\"releaseInfo\":\"2026\",\"genres\":[\"A\xC3\xA7\xC3\xA3o\",\"Drama\"],\"imdbRating\":\"8.4\",\"runtime\":\"2h 10min\"},"
  "{\"id\":\"tt2\",\"type\":\"movie\",\"name\":\"Sem P\xC3\xB4ster\"}]}";

static const char *META =
  "{\"meta\":{\"id\":\"tt9\",\"type\":\"series\",\"name\":\"A \xC3\x9Altima Esta\xC3\xA7\xC3\xA3o\",\"poster\":\"https://img/9.jpg\",\"description\":\"Sinopse\",\"releaseInfo\":\"2026\",\"genres\":[\"Suspense\"],\"imdbRating\":\"8.4\",\"videos\":["
  "{\"id\":\"tt9:1:1\",\"season\":1,\"episode\":1,\"title\":\"O Trem das 23h\",\"thumbnail\":\"https://img/e1.jpg\"},"
  "{\"id\":\"tt9:1:2\",\"season\":1,\"episode\":2,\"title\":\"Plataforma Vazia\"},"
  "{\"id\":\"tt9:2:1\",\"season\":2,\"episode\":1,\"title\":\"Volta\"},"
  "{\"season\":1,\"episode\":9}]}}";

static const char *STREAMS =
  "{\"streams\":["
  "{\"name\":\"CineAddon BR\",\"title\":\"1080p H.264 Dublado\",\"url\":\"https://cdn.x/a.mp4\"},"
  "{\"name\":\"T\",\"infoHash\":\"abc\"},"
  "{\"name\":\"M\",\"url\":\"magnet:?xt=urn:btih:1\"},"
  "{\"name\":\"E\",\"externalUrl\":\"https://y/ext\"},"
  "{\"name\":\"Bad\",\"url\":\"\"},"
  "{\"name\":\"HLS\",\"title\":\"Canal\",\"description\":\"Ao vivo\",\"url\":\"http://x/l.m3u8\",\"behaviorHints\":{\"proxyHeaders\":{\"request\":{\"Referer\":\"https://r\"}}}}"
  "]}";

int main(void) {
    char buf[4096];
    int n = 0;

    // ---- manifest ----
    kc_manifest_t m;
    memset(&m, 0, sizeof m);
    CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ), "https://addon.example/manifest.json", &m) == 0);
    CHECK(strcmp(m.id, "org.cine.br") == 0 && strcmp(m.name, "CineAddon BR") == 0 && strcmp(m.version, "1.2.0") == 0);
    CHECK(strcmp(m.base, "https://addon.example") == 0);
    CHECK(m.types == (KC_TYPE_MOVIE | KC_TYPE_SERIES));
    CHECK(m.nresources == 3 && m.ncatalogs == 2);
    CHECK(strcmp(m.catalogs[0].name, "Em alta") == 0 && m.catalogs[0].nextra == 3);
    CHECK(m.catalogs[0].extra[0].noptions == 2 && strcmp(m.catalogs[0].extra[0].options[0], "A\xC3\xA7\xC3\xA3o") == 0);
    CHECK(m.catalogs[0].extra[1].isRequired == 1 && m.catalogs[1].type[0] && strcmp(m.catalogs[1].id, "series") == 0);
    CHECK(kc_manifest_has(&m, "catalog", "movie", "qualquer") == 1);
    CHECK(kc_manifest_has(&m, "catalog", "series", "x") == 1);
    CHECK(kc_manifest_has(&m, "meta", "movie", "tt1") == 1);
    CHECK(kc_manifest_has(&m, "meta", "movie", "xx1") == 0);
    CHECK(kc_manifest_has(&m, "meta", "series", "tt1") == 1);
    CHECK(kc_manifest_has(&m, "stream", "movie", "xx1") == 1);
    CHECK(kc_manifest_has(&m, "subtitles", "movie", "tt1") == 0);
    { char cid[64] = ""; CHECK(kc_manifest_search_catalog(&m, "movie", cid, sizeof cid) == 1 && strcmp(cid, "top") == 0); }
    { char cid[64] = ""; CHECK(kc_manifest_search_catalog(&m, "series", cid, sizeof cid) == 0); }

    // manifest-level idPrefixes fallback
    {
        const char *J = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":[\"stream\"],\"types\":[\"movie\"],\"idPrefixes\":[\"tt\"]}";
        kc_manifest_t mm; memset(&mm, 0, sizeof mm);
        CHECK(kc_manifest_parse(J, (int)strlen(J), "https://h/manifest.json", &mm) == 0);
        CHECK(kc_manifest_has(&mm, "stream", "movie", "tt9") == 1);
        CHECK(kc_manifest_has(&mm, "stream", "movie", "zz9") == 0);
    }
    // invalid / malformed / truncated manifests
    {
        kc_manifest_t bad;
        const char *J1 = "not json";
        const char *J2 = "{\"name\":\"X\",\"version\":\"1\",\"resources\":[]}";
        const char *J3 = "{\"id\":\"x\",\"name\":\"X\",\"resources\":[]}";
        const char *J4 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\"}";
        const char *J5 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":\"catalog\"}";
        const char *J6 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":[],\"catalogs\":{}}";
        const char *J7 = "<html><body>404</body></html>";
        CHECK(kc_manifest_parse(J1, (int)strlen(J1), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J2, (int)strlen(J2), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J3, (int)strlen(J3), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J4, (int)strlen(J4), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J5, (int)strlen(J5), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J6, (int)strlen(J6), "https://h/manifest.json", &bad) == 0 && bad.ncatalogs == 0);
        CHECK(kc_manifest_parse(J7, (int)strlen(J7), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ) - 10, "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ), "https://h/x.json", &bad) < 0);
    }

    // ---- catalog ----
    {
        kc_meta_t metas[4]; memset(metas, 0, sizeof metas);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG), metas, 4, &n) == 0 && n == 2);
        CHECK(strcmp(metas[0].id, "tt1") == 0 && strcmp(metas[0].name, "Horizonte Vermelho") == 0);
        CHECK(strcmp(metas[0].poster, "https://img/1.jpg") == 0 && strcmp(metas[0].releaseInfo, "2026") == 0);
        CHECK(metas[0].ngenres == 2 && strcmp(metas[0].genres[0], "A\xC3\xA7\xC3\xA3o") == 0);
        CHECK(fabsf(metas[0].imdbRating - 8.4f) < 0.01f && strcmp(metas[0].runtime, "2h 10min") == 0);
        CHECK(metas[1].poster[0] == '\0' && metas[1].ngenres == 0);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG), metas, 1, &n) == 0 && n == 1);
        const char *B1 = "{\"metas\":\"oops\"}", *B2 = "{}", *B3 = "[]", *B4 = "{\"metas\":[]}", *B5 = "{\"metas\":[{\"name\":\"sem id\"}]}";
        CHECK(kc_catalog_parse(B1, (int)strlen(B1), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B2, (int)strlen(B2), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B3, (int)strlen(B3), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B4, (int)strlen(B4), metas, 4, &n) == 0 && n == 0);
        CHECK(kc_catalog_parse(B5, (int)strlen(B5), metas, 4, &n) == 0 && n == 0);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG) - 20, metas, 4, &n) < 0);
    }

    // ---- meta + videos ----
    {
        kc_meta_detail_t d; memset(&d, 0, sizeof d);
        CHECK(kc_meta_parse(META, (int)strlen(META), &d) == 0);
        CHECK(strcmp(d.meta.id, "tt9") == 0 && strcmp(d.meta.type, "series") == 0 && d.nvideos == 3);
        CHECK(d.videos[1].season == 1 && d.videos[1].episode == 2 && strcmp(d.videos[1].title, "Plataforma Vazia") == 0);
        CHECK(strcmp(d.videos[0].thumbnail, "https://img/e1.jpg") == 0 && d.videos[2].season == 2);
        CHECK(fabsf(d.meta.imdbRating - 8.4f) < 0.01f);
        const char *M1 = "{\"meta\":{\"id\":\"tt1\",\"type\":\"movie\",\"name\":\"Filme\"}}";
        const char *M2 = "{\"meta\":[]}", *M3 = "{}";
        CHECK(kc_meta_parse(M1, (int)strlen(M1), &d) == 0 && d.nvideos == 0 && strcmp(d.meta.name, "Filme") == 0);
        CHECK(kc_meta_parse(M2, (int)strlen(M2), &d) < 0);
        CHECK(kc_meta_parse(M3, (int)strlen(M3), &d) < 0);
        CHECK(kc_meta_parse(META, (int)strlen(META) - 15, &d) < 0);
    }

    // ---- streams ----
    {
        kc_stream_t st[8]; int cnt = 0, ign = 0; memset(st, 0, sizeof st);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS), 3, st, 8, &cnt, &ign) == 0);
        CHECK(cnt == 2 && ign == 4);
        CHECK(strcmp(st[0].url, "https://cdn.x/a.mp4") == 0 && strcmp(st[0].title, "1080p H.264 Dublado") == 0 && st[0].addonIdx == 3);
        CHECK(strcmp(st[1].url, "http://x/l.m3u8") == 0 && strcmp(st[1].description, "Ao vivo") == 0);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS), 0, st, 1, &cnt, &ign) == 0 && cnt == 1);
        const char *S1 = "{\"streams\":{}}", *S2 = "{\"streams\":[]}";
        CHECK(kc_streams_parse(S1, (int)strlen(S1), 0, st, 8, &cnt, &ign) < 0);
        CHECK(kc_streams_parse(S2, (int)strlen(S2), 0, st, 8, &cnt, &ign) == 0 && cnt == 0 && ign == 0);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS) - 12, 0, st, 8, &cnt, &ign) < 0);
    }

    // ---- addons.json text ----
    {
        kc_addon_t a[2], b[16]; int c = 0; memset(a, 0, sizeof a);
        strcpy(a[0].url, "https://a/manifest.json"); strcpy(a[0].base, "https://a");
        strcpy(a[0].name, "CineAddon BR"); strcpy(a[0].version, "1.2.0"); a[0].enabled = 1;
        strcpy(a[1].url, "http://b:7000/manifest.json"); a[1].enabled = 0;
        int blen = kc_addons_text_build(a, 2, buf, (int)sizeof buf);
        CHECK(blen > 0 && blen == (int)strlen(buf));
        memset(b, 0, sizeof b);
        CHECK(kc_addons_text_parse(buf, blen, b, 16, &c) == 0 && c == 2);
        CHECK(strcmp(b[0].url, a[0].url) == 0 && strcmp(b[0].base, "https://a") == 0 && strcmp(b[0].name, "CineAddon BR") == 0 && strcmp(b[0].version, "1.2.0") == 0 && b[0].enabled == 1);
        CHECK(strcmp(b[1].url, a[1].url) == 0 && b[1].base[0] == '\0' && b[1].name[0] == '\0' && b[1].enabled == 0);
        const char *A1 = "{\"addons\":[]}", *A2 = "lixo", *A3 = "{\"addons\":[{\"url\":\"https://x/manifest.json\"},{\"base\":\"sem url\"}]}";
        CHECK(kc_addons_text_parse(A1, (int)strlen(A1), b, 16, &c) == 0 && c == 0);
        CHECK(kc_addons_text_parse(A2, (int)strlen(A2), b, 16, &c) < 0);
        CHECK(kc_addons_text_parse(A3, (int)strlen(A3), b, 16, &c) == 0 && c == 1 && b[0].enabled == 1);
        // cap at max and at KC_MAX_ADDONS
        CHECK(kc_addons_text_parse(buf, blen, b, 1, &c) == 0 && c == 1);
        char big[8192]; int p = snprintf(big, sizeof big, "{\"addons\":[");
        for (int i = 0; i < 20; i++) p += snprintf(big + p, sizeof big - p, "%s{\"url\":\"https://h%d/manifest.json\",\"enabled\":true}", i ? "," : "", i);
        snprintf(big + p, sizeof big - p, "]}");
        CHECK(kc_addons_text_parse(big, (int)strlen(big), b, 16, &c) == 0 && c == 16);
        CHECK(kc_addons_text_build(b, 2, buf, 8) == -1);
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("test_kc_json: ok\n");
    return 0;
}
```

- [ ] **Step 2: Adicionar regra ao `tests/host/Makefile` e rodar para ver falhar**

Acrescentar `test_kc_json` a `TESTS` e:

```make
test_kc_json: test_kc_json.c $(SRC)/kc_json.c $(SRC)/kc_core.c $(SRC)/cJSON.c
	$(CC) $(CFLAGS) -I$(SRC) -o $@ test_kc_json.c $(SRC)/kc_json.c $(SRC)/kc_core.c $(SRC)/cJSON.c -lm
```

Run: `make -C tests/host test_kc_json && ./tests/host/test_kc_json`
Expected: FAIL (link: `kc_manifest_parse` indefinido).

- [ ] **Step 3: Implementar `kc_json.c`/`kc_json.h`**

Usar `cJSON_ParseWithLength(json, (size_t)len)`; nunca confiar em `json` terminado em NUL. Regras:
- Cópia de strings: helper `copy_str(dst, cap, cJSON *item)` que aceita `cJSON_String` (copia truncando) e, para `releaseInfo`/`runtime`/`imdbRating`, também `cJSON_Number` (formata com `%.0f` ou `%.2f`). Campo ausente/tipo errado → string vazia, nunca falha.
- `kc_manifest_parse`: exige objeto raiz, `id`/`name`/`version` strings não vazias e `resources` array (senão -1). `types`: array de strings → bitmask (`movie`→MOVIE, `series`→SERIES, `tv`/`channel`→TV; ignora desconhecidos). `resources`: item string → `{name, types=manifest.types, 0 prefixes}`; item objeto → `name`, `types` (fallback manifest.types), `idPrefixes` (até 8, 32 bytes cada). `catalogs`: array (não-array → 0 catálogos, ok); cada objeto exige `type` e `id`; `name` padrão = `id`; `extra` até 4 objetos `{name, options[8], isRequired}`. `base` via `kc_manifest_base(url, ...)`; se a URL não for manifest válido → -1. `idPrefixes` no topo do manifest: até 8.
- `kc_manifest_has`: primeiro recurso com `name == resource`; tipo precisa estar em `types`; se `resource` não é `"catalog"`, prefixos = `resource.idPrefixes` se houver, senão `manifest.idPrefixes`; com prefixos, `id` precisa começar com um deles.
- `kc_manifest_search_catalog`: primeira `catalog` com `type` igual e um `extra` chamado `"search"` → copia `id`, retorna 1.
- `kc_catalog_parse`: raiz objeto com `metas` array (senão -1); cada meta exige `id` string não vazia (senão pula); copia `type`, `name`, `poster`, `background`, `description`, `releaseInfo`, `genres` (até 8; se for string única, vira 1 gênero), `imdbRating` (float via `atof`/`valuedouble`), `runtime`; para em `max`.
- `kc_meta_parse`: raiz objeto com `meta` objeto (senão -1); copia campos de `meta`; `videos` array opcional (até 400): exige `id`; `season`/`episode` int; `title`, `thumbnail`.
- `kc_streams_parse`: raiz objeto com `streams` array (senão -1); para cada item: se `url` existe e `kc_is_direct_url(url)` → aceita (até `max`) copiando `name`, `title`, `description`, `url`, `addonIdx`; senão `(*ignored)++`. `*count` = aceitos; `*ignored` = rejeitados.
- `kc_addons_text_parse`: raiz objeto com `addons` array (senão -1); cada item exige `url` string não vazia (senão pula); `base`, `name`, `version` opcionais; `enabled` bool (ausente → 1); para em `max`.
- `kc_addons_text_build`: monta `{"addons":[...]}` com cJSON (`url`, `base`, `name`, `version`, `enabled`), imprime compacto com `cJSON_PrintUnformatted`, copia para `out` se couber (`cap` inclui o NUL) e libera; overflow → -1; devolve o tamanho.
- Liberar todo cJSON com `cJSON_Delete` em todos os caminhos (incluindo erro).

- [ ] **Step 4: Rodar teste e ver passar**

Run: `make -C tests/host test_kc_json && ./tests/host/test_kc_json`
Expected: `test_kc_json: ok`

- [ ] **Step 5: Commit**

```bash
git add app/src/kc_json.c app/src/kc_json.h tests/host/test_kc_json.c tests/host/Makefile
git commit -m "feat: KaosCine JSON parsers for manifests, catalogs, meta, streams and addons"
```

---

### Task 5: `kc_addons` — store em `/data/kaoscine`, cache de manifests e worker de rede

**Files:**
- Create: `app/src/kc_addons.h`, `app/src/kc_addons.c`

**Interfaces:**
- Consumes: `kc_model.h`, `kc_core.h`, `kc_json.h`, `aseg.h` (`aseg_fetch_opts`, `ASEG_CH_BG`, `AsegOpts`), `tls.h` (`tls_set_verify`, `tls_verify_enabled`), `orbis/libkernel.h`.
- Produces (`kc_addons.h`):
  - `void kc_addons_init(void);`
  - `int kc_addon_count(void);` `const kc_addon_t *kc_addon_at(int idx);` `const kc_manifest_t *kc_addon_manifest(int idx);` `int kc_addon_online(int idx);` `int kc_addon_validated(int idx);`
  - `int kc_addon_add(const char *manifestUrl);` (0 enfileirado, -1 URL inválida, -2 duplicado/cheio) `int kc_addon_remove(int idx);` `int kc_addon_toggle(int idx);`
  - `typedef struct { int addonIdx; char type[16]; char id[64]; char name[96]; int hasSearch; int hasGenre; } kc_catalog_ref_t;` `int kc_catalog_refs(const char *type, kc_catalog_ref_t *out, int max);`
  - `int kc_addon_for_resource(const char *resource, const char *type, const char *id);` (índice ou -1) `int kc_addons_search_capable(int *out, int max);` (índices de addons habilitados com catálogo de busca em movie ou series)
  - `enum { KC_REQ_MANIFEST = 1, KC_REQ_CATALOG, KC_REQ_SEARCH, KC_REQ_META, KC_REQ_STREAMS };`
  - `typedef struct { int kind, addonIdx, batch, last, ok, len; char type[16]; uint8_t *body; } kc_reply_t;` (`body` malloc'd; chamador faz `free`)
  - `int kc_request_catalog(int addonIdx, const char *type, const char *catId, const char *genre, int skip);`
  - `int kc_request_search(const char *query, const int *addonIdxs, int n);`
  - `int kc_request_meta(int addonIdx, const char *type, const char *id);`
  - `int kc_request_streams(const char *type, const char *id, const int *addonIdxs, int n);`
  - `int kc_poll_reply(kc_reply_t *out);` (1 se entregou)
  - `int kc_net_fetch(const char *url, int maxBytes, uint8_t **buf, int *len);` (0 ok, <0 erro)

- [ ] **Step 1: Implementar `kc_addons.c`/`kc_addons.h`**

Estado e comportamento fixados:
- Store: `static kc_addon_t g_addons[KC_MAX_ADDONS]; static int g_n; static kc_manifest_t g_man[KC_MAX_ADDONS]; static uint8_t g_manOk[KC_MAX_ADDONS], g_online[KC_MAX_ADDONS];`
- `kc_addons_init`: cria `KC_DATA_DIR`, `KC_MANIFEST_DIR`, `KC_CACHE_DIR` com `sceKernelMkdir(..., 0777)` (ignora erro se existir); lê `KC_ADDONS_PATH` (até 64 KB) com `kc_addons_text_parse` (falha → lista vazia); para cada addon lê `kc_manifest_path(url)` (até 2 MB) e faz `kc_manifest_parse(body, len, url, &g_man[i])`; `g_manOk[i]=1` e `g_online[i]=1` se parse ok. Cria mutex (`scePthreadMutexInit`) e worker (`scePthreadCreate`, stack 512 KB como `logo.c`) e enfileira um lote de refresh `KC_REQ_MANIFEST` para todos os addons habilitados (silencioso: a UI só consome e ignora).
- Persistência: `save_addons()` → `kc_addons_text_build` + grava `KC_ADDONS_PATH ".tmp"` (`sceKernelOpen` com `0x0201|0x0400`), `sceKernelClose`, `sceKernelRename(tmp, path)`; se rename falhar grava direto. `save_manifest_cache(i)` grava o corpo bruto do manifest em `kc_manifest_path(url)` (tmp+rename).
- `kc_addon_add(url)`: `trim` de espaços; `kc_manifest_base` precisa retornar 0; duplicado (mesmo `url`) ou `g_n == KC_MAX_ADDONS` → -2/-1; adiciona com `enabled=1`, cache vazio, `g_manOk=0`, `g_online=1`; salva; enfileira lote `KC_REQ_MANIFEST` só para esse addon; retorna 0.
- `kc_addon_remove(idx)`: remove deslocando arrays (addon, manifest, flags), salva, retorna 0 (índice inválido → -1). `kc_addon_toggle(idx)`: inverte `enabled`, salva, retorna novo estado (índice inválido → -1).
- Lotes e worker: `typedef struct { int kind, addonIdx; char type[16]; char url[KC_URL_MAX]; } KcItem;` fila de lote corrente `KcItem g_batch[16]; int g_batchN, g_batchPos, g_batchId;` sob mutex. `kc_request_*` monta os itens (URLs já resolvidas com `kc_manifest_base`/`kc_url_join`/`kc_catalog_url`/`kc_extra_build`; para streams, id literal sem encode; para search, expande cada addon em movie e series via `kc_manifest_search_catalog`; para streams, só addons com `kc_manifest_has(m,"stream",type,id)`), substitui o lote pendente e incrementa `g_batchId` (lotes antigos são descartados pelo worker ao iniciar o próximo item: compara `batchId`). Se não houver itens → retorna 0 sem tocar no lote atual. Worker: pega próximo item do lote atual, faz `kc_net_fetch(url, 2*1024*1024, ...)`, empurra `kc_reply_t` na fila de respostas (até 32; mutex) com `batch`, `last = (último item do lote)`, `ok`, `body/len`; para `KC_REQ_MANIFEST`: em `ok` faz `kc_manifest_parse` (precisa `g_manOk` etc. sob mutex), preenche `base/name/version` do addon, salva cache do manifest e `addons.json`, `g_online=1`; em falha `g_online=0`. Resposta de manifest sai com `body=NULL, len=0` (já consumida).
- `kc_net_fetch`: `int prev = tls_verify_enabled(); tls_set_verify(0);` `AsegOpts o = {0}; o.maxBytes = maxBytes + 1; o.budgetUs = 20ULL*1000*1000;` `aseg_fetch_opts(ASEG_CH_BG, url, &b, &len, &o)`; restaura `tls_set_verify(prev)` sempre; sucesso se rc==0, `b != NULL`, `len > 0`, `len <= maxBytes`; senão libera e devolve -1.
- `kc_catalog_refs(type, out, max)`: para cada addon `i` com `g_manOk[i] && enabled`, cada catálogo `c` de `g_man[i]` com `c.type == type` → `{i, type, c.id, c.name, hasSearch (extra "search"), hasGenre (extra "genre" com noptions > 0)}`.
- `kc_addon_for_resource(resource, type, id)`: primeiro addon habilitado com `g_manOk` e `kc_manifest_has(&g_man[i], resource, type, id)` → i, senão -1.
- `kc_poll_reply`: pop não-bloqueante da fila de respostas (mutex).

- [ ] **Step 2: Compilar no CI**

```bash
git add app/src/kc_addons.c app/src/kc_addons.h
git commit -m "feat: KaosCine addon store and network worker"
git push kaos main
```

Verificar: `gh run watch -R DriNGK-777/KaosCine-PS4 <run-id>` → `pkg-linux` verde (o wildcard `src/*.c` do Makefile compila `kc_addons.c`; nenhum `.c` novo pode ser incluído só por outro ainda inexistente).

---

### Task 6: `posters` — cache em disco + LRU + worker de pôsteres

**Files:**
- Create: `app/src/posters.h`, `app/src/posters.c`

**Interfaces:**
- Consumes: `kc_core.h` (`kc_fnv64`, `kc_cache_path`, `kc_cache_victims`), `kc_model.h` (`KC_CACHE_DIR`), `aseg.h` (`ASEG_CH_IMG`), `stb_image.h` (declarações; a implementação já está em `logo_image.c` — NÃO definir `STB_IMAGE_IMPLEMENTATION`), `gfx.h` (`gfx_image`), `orbis/libkernel.h`.
- Produces (`posters.h`): `void poster_init(void);` `void poster_tick(void);` `void poster_request(const char *url);` `int poster_draw(Gfx *g, int x, int y, int w, int h, const char *url);` (1 se desenhou; 0 = placeholder, UI desenha).

- [ ] **Step 1: Implementar `posters.c`/`posters.h`**

Fixado:
- Constantes: `POSTER_SLOTS 48`, `POSTER_W 300`, `POSTER_H 450`, `POSTER_MAX_BYTES (4*1024*1024)`, `POSTER_BUDGET_US (12ULL*1000*1000)`, `POSTER_FILES_MAX 400`, `POSTER_RETRY_US (60ULL*1000*1000)`.
- Slots (main thread): `{ uint64_t key; uint32_t *px; int w, h; uint32_t id; uint64_t used; uint64_t retryAt; }`; `key = kc_fnv64(url)` (0 → 1). `px` ARGB `0xFF000000 | r<<16 | g<<8 | b`.
- Worker (padrão `logo.c`): fila de pedidos (até 64, dedupe por key, mais novo primeiro), `Done` até 16; `poster_request(url)` só enfileira se não houver slot nem pedido pendente.
- Worker: 1) lê `kc_cache_path(url)` (até 4 MB); 2) se não decodificar, `aseg_fetch_opts(ASEG_CH_IMG, url, &buf, &len, &o)` com `maxBytes=POSTER_MAX_BYTES`, `budgetUs=POSTER_BUDGET_US`; grava `cache/<key>.img` (tmp + `sceKernelRename`), poda se necessário, decodifica; 3) decodifica com `stbi_load_from_memory` (RGBA) e reduz por amostragem para caber em 300x450 mantendo proporção (dimensões de saída no slot); falha → `Done` com `px=NULL`.
- Poda: lista `KC_CACHE_DIR` com `sceKernelOpen(dir, O_RDONLY|O_DIRECTORY)` + `sceKernelGetdents` (entradas `.img`), `sceKernelStat` para mtime (segundos) e tamanho; se contagem > 400 chama `kc_cache_victims(mtimes, used=0, n, 400, victims, 32)` e apaga com `sceKernelUnlink`; repete até sobrar <= 400 (ou nada a apagar).
- `poster_tick` (main thread, chamado antes de desenhar, como `logo_tick`): adota `Done` (substitui slot de mesma key; slot livre; ou o de menor `used`); `used = ++g_frame`. Slot com `px == NULL`: `retryAt = agora + POSTER_RETRY_US` (usa `sceKernelGetProcessTime()`).
- `poster_draw`: key 0/vazio → 0. Slot com `px`: `gfx_image(g, x, y, w, h, px, w, h, id)`, `used = ++g_frame`, retorna 1. Slot falho e `agora < retryAt` → 0 sem pedir. Senão `poster_request(url)` e retorna 0.

- [ ] **Step 2: Commit e verificar no CI**

```bash
git add app/src/posters.c app/src/posters.h
git commit -m "feat: KaosCine poster cache with disk LRU and worker"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 7: `ime` — teclado na tela do KaosCine (+ IME nativo opcional)

**Files:**
- Create: `app/src/ime.h`, `app/src/ime.c`
- Modify: `app/Makefile` (bloco opcional `IME_NATIVE=1`: `CFLAGS += -DKC_USE_NATIVE_IME` e `LIBS += -lSceImeDialog`; padrão desligado)

**Interfaces:**
- Consumes: `kc_core.h` (`KcText`, `kc_text_init/insert/backspace`), `kc_theme.h` (Task 8; se a Task 8 ainda não rodou, criar `kc_theme.h` aqui já com a paleta completa), `gfx.h`, `ui.h`, `orbis/Pad.h` (`ORBIS_PAD_BUTTON_*`).
- Produces (`ime.h`): `void ime_init(void);` `int ime_open(const char *title, const char *initial, int maxLen);` (1 = nativo abriu, 0 = teclado na tela) `int ime_active(void);` `int ime_poll(char *out, int cap);` (1 enviado, 0 aberto, -1 cancelado) `void ime_input(uint32_t pressed, uint32_t held, uint64_t nowUs);` `void ime_draw(Gfx *g, uint64_t nowUs);`

- [ ] **Step 1: Criar `kc_theme.h` (paleta) se ainda não existir**

```c
#ifndef KC_THEME_H
#define KC_THEME_H
#include "gfx.h"
static const GfxColor KC_BG       = { 0x0B, 0x0B, 0x0E };
static const GfxColor KC_SIDE     = { 0x0E, 0x0E, 0x13 };
static const GfxColor KC_CARD     = { 0x16, 0x16, 0x1D };
static const GfxColor KC_CARD_HI  = { 0x1B, 0x1B, 0x24 };
static const GfxColor KC_LINE     = { 0x26, 0x26, 0x30 };
static const GfxColor KC_ACCENT   = { 0xE5, 0x09, 0x14 };
static const GfxColor KC_ACCENT2  = { 0xFF, 0x2A, 0x35 };
static const GfxColor KC_TXT      = { 0xF2, 0xF2, 0xF5 };
static const GfxColor KC_MUT      = { 0x8A, 0x8A, 0x96 };
static const GfxColor KC_DIM      = { 0x5E, 0x5E, 0x6B };
static const GfxColor KC_GREEN    = { 0x2E, 0xCC, 0x71 };
static const GfxColor KC_GOLD     = { 0xFF, 0xC2, 0x4B };
static const GfxColor KC_INK      = { 0x07, 0x07, 0x0B };
#endif
```

- [ ] **Step 2: Implementar `ime.c`/`ime.h` (teclado na tela como caminho padrão)**

Layout e regras fixados:
- Modos: `IME_ABC` (minúsculas), `IME_ABC_UP` (maiúsculas), `IME_SYM` (símbolos). Linhas 0-2 (10 teclas): `abc`: `"abcdefghij"`, `"klmnopqrst"`, `"uvwxyz0123"`; `ABC`: mesmas em maiúsculas; `SYM`: `":/.-_?=&%#"`, `"+@,~()[]!*"`, `"0123456789"`. Linha 3 (6 teclas): tecla de modo (`"Aa"`/`"aA"`/`"abc"`), `"Símb"`/`"123"`, `"Espaço"`, `"Apagar"`, `"OK"`, `"Cancelar"`.
- Cursor `(row 0..3, col)`: linha 3 tem 6 colunas; esquerda/direita com wrap na linha; cima/baixo mapeiam `col = col * novasCols / colsAntigas`.
- `X`: ativa a tecla (letra/símbolo → `kc_text_insert`; modo → alterna `ABC ↔ ABC_UP`, `Símb` → `SYM`/`abc`; Espaço → `" "`; Apagar → `kc_text_backspace`; OK → submete; Cancelar → cancela). `Circle`: cancela. `Square`: backspace; segurando (`held`), após 400 ms apaga a cada 150 ms.
- `ime_open`: guarda título, `kc_text_init(&t, maxLen, initial)`, abre no cursor `(0,0)`, modo `ABC`, `ime_init()` implícito se preciso; retorna 0 (com `KC_USE_NATIVE_IME` indefinido, sempre 0).
- `ime_poll`: se submetido → copia `t.buf` para `out`, fecha, retorna 1; se cancelado → fecha, retorna -1; senão 0.
- `ime_draw`: desenha só quando o teclado na tela está ativo: painel `gfx_round_a` em `KC_CARD` opaco de `x=330..1890`, `y=540..1044`, raio 26; título em `KC_MUT`; campo de texto (fundo `KC_SIDE`, texto `KC_TXT` + cursor `KC_ACCENT2` piscando com `nowUs`); teclas 78 px de altura, largura `(1540-2*30-9*10)/10 = 139` px (linha 3: 6 teclas de ~236 px), fundo `KC_CARD_HI`, foco `KC_ACCENT` com texto branco; dicas na base: `ui_hints` com X Selecionar / O Cancelar / □ Apagar.
- `#ifdef KC_USE_NATIVE_IME`: usar `sceImeDialogInit(&setting, &ext)` (2 args, header OpenOrbis v0.5.4), `OrbisImeDialogSetting` com `type = ORBIS_TYPE_TYPE_URL`, `inputTextBuffer` = `wchar_t buf[256]` próprio (o `OrbisDialogResult` do header não traz texto), `sceImeDialogGetStatus()` (`ORBIS_DIALOG_STATUS_STOPPED` → `sceImeDialogGetResult` + `endstatus == ORBIS_DIALOG_OK` → converte `wchar_t` para UTF-8 com `wcstombs`; `sceImeDialogTerm()`). `ime_input`/`ime_draw` viram no-op no modo nativo. Não linkar `-lSceImeDialog` no build padrão.

- [ ] **Step 3: Commit e verificar no CI**

```bash
git add app/src/ime.c app/src/ime.h app/src/kc_theme.h app/Makefile
git commit -m "feat: KaosCine on-screen keyboard"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 8: `AppMode` no `main.c` + seletor de modo + menu do PS4 Cast (stubs do cinema)

**Files:**
- Create: `app/src/ui_kaoscine.h`, `app/src/ui_kaoscine.c` (seletor, menu do Cast e stubs do cinema)
- Modify: `app/src/main.c` (enums, remoção do home legado, loop, `draw_lobby`)

**Interfaces:**
- Consumes: `gfx.h`, `ui.h`, `kc_theme.h`, `ime.h` (Task 7).
- Produces (`ui_kaoscine.h`):
  - `#define KC_ORIGIN_IPTV 1` `#define KC_ORIGIN_CINEMA 2`
  - `enum { KC_ACT_NONE = 0, KC_ACT_PLAY_CINEMA, KC_ACT_PLAY_IPTV, KC_ACT_TO_CHOOSE, KC_ACT_TO_CAST, KC_ACT_EXIT };`
  - `typedef struct { int kind; char url[KC_URL_MAX]; int chan; } KcAction;`
  - `void kc_ui_init(void);` `void kc_ui_enter(void);` `void kc_ui_show_live(void);` `void kc_ui_tick(uint64_t nowUs);` `void kc_ui_input(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act);` `void kc_ui_draw(Gfx *g, uint64_t nowUs);`
  - `void kc_hud_draw(Gfx *g, int origin, uint64_t nowUs);` `void kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs);`
  - `enum { KC_CHOOSE_NONE = 0, KC_CHOOSE_CINEMA, KC_CHOOSE_CAST, KC_CHOOSE_EXIT };` `void kc_choose_reset(void);` `int kc_choose_input(uint32_t pressed);` `void kc_choose_draw(Gfx *g, uint64_t nowUs);`
  - `void kc_cast_menu_show(void);` `int kc_cast_menu_active(void);` `int kc_cast_menu_input(uint32_t pressed);` (1 = voltar ao seletor, 2 = sair do app, 0 = nada) `void kc_cast_menu_draw(Gfx *g);`
- Produces (`main.c`): `typedef enum { MODE_CHOOSE = 0, MODE_CINEMA, MODE_CAST } AppMode;` `typedef enum { PLAYBACK_CAST = 0, PLAYBACK_IPTV = 1, PLAYBACK_CINEMA = 2 } PlaybackOrigin;`

- [ ] **Step 1: Criar `ui_kaoscine.h` com as declarações acima e `ui_kaoscine.c` com seletor, menu do Cast e stubs**

- Seletor (`kc_choose_*`): estado `{ int sel; int confirmExit; }`, `kc_choose_reset()` zera. `kc_choose_input`: se `confirmExit`: X → `KC_CHOOSE_EXIT`; Circle → `confirmExit=0`; resto consumido. Senão: Left/Right alternam `sel` 0↔1; X → `sel==0 ? KC_CHOOSE_CINEMA : KC_CHOOSE_CAST`; Options → `confirmExit=1`. `kc_choose_draw`: fundo `KC_BG` com faixas translúcidas de destaque (vermelho à esquerda, azul `KC_CAST_BLUE {0x5B,0x8C,0xFF}` à direita), kicker "KAOSCINE PS4", título "O que você quer fazer?", dois cartões 780x560 (gap 72, top 290): ícone desenhado com primitivas (filme/play no cartão cinema; cast no cartão Cast), "KAOSCINE" (KAOS branco + CINE vermelho) / "PS4 Cast", descrição, chips de recursos, "✕ Abrir"; foco = borda 4 px (vermelho no cinema, azul no Cast) e cartão `KC_CARD_HI`; dicas embaixo (`ui_hints`: ◀▶ Escolher, ✕ Abrir, OPTIONS Sair do aplicativo). Com `confirmExit`: cartão central "Sair do aplicativo?" + `ui_error_card`-like com `ui_hints` X Sim / O Não (desenhado por cima).
- Menu do Cast (`kc_cast_*`): `kc_cast_menu_show()` → `active=1, sel=0`; `kc_cast_menu_input`: Up/Down alternam 2 linhas ("Voltar ao seletor", "Sair do aplicativo"), X → 1 ou 2 e fecha, Circle/Options → fecha e retorna 0; `kc_cast_menu_draw`: painel central 560x230 `KC_CARD` (tema azul do Cast: destaque `KC_CAST_BLUE`, texto `{0xF3,0xF6,0xFF}`), duas linhas com a selecionada em pílula azul.
- Stubs do cinema (substituídos nas Tasks 9-14): `kc_ui_init` zera estado; `kc_ui_enter` idem; `kc_ui_show_live` no-op; `kc_ui_tick` no-op; `kc_ui_input` só trata Circle → `act->kind = KC_ACT_TO_CHOOSE`; `kc_ui_draw` pinta `KC_BG` e escreve "KAOSCINE" no topo; `kc_hud_draw`/`kc_connecting_draw` vazios.
- `#include "kc_model.h"` em `ui_kaoscine.h` para `KC_URL_MAX`.

- [ ] **Step 2: Editar `main.c` — enums, remoções e loop**

1. Includes novos: `#include "ui_kaoscine.h"`, `#include "kc_core.h"`.
2. Enums (linhas 312-313): remover `HomeMode`, `HOME_MODE_PATH`, `home_mode_load`, `home_mode_save`; manter `PlaybackOrigin` ampliado com `PLAYBACK_CINEMA = 2`; adicionar `AppMode`.
3. Remover funções que ficam sem uso (senão `WERROR=1` falha): `draw_home_tabs` (385-396), `draw_channel_home` (882-1002). Manter `clip_text`, `draw_prog_bar` (usado em `draw_channel_banner`), `chan_epg`, `prog_pct`, `prog_line`, `chan_filtered_pos`, `chan_rail_for_abs`, `draw_channel_guide`, `draw_channel_banner`.
4. `draw_lobby`: remover `draw_home_tabs(...)` e o `#ifdef BOOT_MINIMAL` em volta; linha final (468-469) vira:
   `ctext(g, 1010, net_ok ? "Options  switch mode / exit      Square  pair extension      Triangle  exit" : "Options  switch mode / exit        Triangle  exit", 2, MUT, 0);`
5. Em `main`: `AppMode appMode = MODE_CHOOSE;` `KcStickRepeat stick; memset(&stick, 0, sizeof stick);` `kc_ui_init(); kc_choose_reset();` (antes do loop); remover `HomeMode homeMode = home_mode_load();`.
6. No loop, logo após o bloco do touchpad (`if (pressed & ORBIS_PAD_BUTTON_TOUCH_PAD) statsOn = !statsOn;`) e antes do bloco `g_menuOpen`, inserir:

```c
        if (appMode == MODE_CHOOSE && !player_started()) {
            int c = kc_choose_input(pressed); pressed = 0;
            if (c == KC_CHOOSE_CINEMA) { appMode = MODE_CINEMA; kc_ui_enter(); }
            else if (c == KC_CHOOSE_CAST) appMode = MODE_CAST;
            else if (c == KC_CHOOSE_EXIT) { player_stop(); running = 0; break; }
        } else if (appMode == MODE_CAST && !player_started()) {
            if (kc_cast_menu_active()) {
                int a = kc_cast_menu_input(pressed); pressed = 0;
                if (a == 1) { appMode = MODE_CHOOSE; kc_choose_reset(); }
                else if (a == 2) { player_stop(); running = 0; break; }
            } else {
                if ((pressed & ORBIS_PAD_BUTTON_OPTIONS)) { kc_cast_menu_show(); pressed &= ~ORBIS_PAD_BUTTON_OPTIONS; }
                if ((pressed & ORBIS_PAD_BUTTON_SQUARE) && net_ok) {
                    httpd_pairing_window_open(120);
                    notify("Pairing open for 2 minutes - pair the Chrome extension now");
                    pressed &= ~ORBIS_PAD_BUTTON_SQUARE;
                }
            }
        } else if (appMode == MODE_CINEMA && !player_started()) {
            KcAction act; memset(&act, 0, sizeof act);
            kc_ui_input(pressed, held, now, &act); pressed = 0;
            if (act.kind == KC_ACT_PLAY_CINEMA) {
                playbackOrigin = PLAYBACK_CINEMA; everDrew = 0; reconnecting = 0; reconnects = 0;
                player_play_async(act.url); hudUntil = now + 5000000ULL;
            } else if (act.kind == KC_ACT_PLAY_IPTV) {
                char curl[1024];
                if (httpd_chan_get(act.chan, NULL, 0, curl, sizeof(curl))) {
                    httpd_chan_set_current(act.chan); playbackOrigin = PLAYBACK_IPTV; guideOpen = 0;
                    player_play_async(curl); everDrew = 0; reconnecting = 0; reconnects = 0; hudUntil = now + 5000000ULL;
                }
            } else if (act.kind == KC_ACT_TO_CHOOSE) { appMode = MODE_CHOOSE; kc_choose_reset(); }
            else if (act.kind == KC_ACT_TO_CAST) appMode = MODE_CAST;
            else if (act.kind == KC_ACT_EXIT) { player_stop(); running = 0; break; }
        }
```

7. Remover o bloco inteiro `// ---- idle mode switch + Live TV home browser ----` (linhas 1359-1428).
8. Bloco de saída por Triângulo (linhas 1601-1605) vira: `if (appMode == MODE_CAST && (pressed & ORBIS_PAD_BUTTON_TRIANGLE)) { player_stop(); running = 0; break; }`.
9. `httpd_take_play_request` (linha 1618): trocar `homeMode = HOME_CAST;` por `appMode = MODE_CAST;`.
10. `httpd_take_player_request` (linha 1636): trocar `homeMode = ...` por: se `PLAYBACK_IPTV` → `appMode = MODE_CINEMA; kc_ui_enter(); kc_ui_show_live();`; senão `appMode = MODE_CAST;`.
11. Autoplay `httpd_take_next` (linha 1685): `homeMode = HOME_CAST;` → `appMode = MODE_CAST;`.
12. Após `uint64_t now = ...` e `pressed`/`held`: chamar `if (appMode == MODE_CINEMA) kc_ui_tick(now);`.
13. No bloco `else if (!reconnecting)` (linhas 1798-1804), trocar o corpo por:

```c
            if (appMode == MODE_CHOOSE) kc_choose_draw(&g, now);
            else if (appMode == MODE_CAST) draw_lobby(&g, ip, net_ok);
            else kc_ui_draw(&g, now);
            everDrew = 0;
```

14. Após o bloco do lobby/guia/banner (antes de `if (reconnecting)` ou depois dos overlays de erro), adicionar: `if (appMode == MODE_CAST && !player_started() && kc_cast_menu_active()) kc_cast_menu_draw(&g);`.
15. Player com `PLAYBACK_CINEMA` nesta tarefa ainda usa `draw_hud(&g, playbackOrigin)` (que trata `origin == PLAYBACK_IPTV` como Live TV e o resto como "Playing"); a Task 12 troca pelo HUD cinema.
16. `draw_lobby` com `BOOT_MINIMAL`: o `#ifdef` que chamava `draw_home_tabs` sai junto.

- [ ] **Step 3: Commit e verificar no CI**

```bash
git add app/src/ui_kaoscine.h app/src/ui_kaoscine.c app/src/main.c
git commit -m "feat: KaosCine app modes with mode chooser and PS4 Cast menu"
git push kaos main
```

Esperado: `pkg-linux` verde. Conferir no log do job que `main.c`, `ui_kaoscine.c` e `ime.c` compilaram sem warning (`WERROR=1`).

---

### Task 9: Shell do cinema (sidebar, abas, foco, analógico, diálogo de saída)

**Files:**
- Modify: `app/src/ui_kaoscine.c` (substituir stubs do cinema por shell + estado)
- Modify: `app/src/main.c` (`PadState.lx/ly`, `pad_stick`, uso do `kc_stick_repeat`)

**Interfaces:**
- Consumes: `kc_theme.h`, `kc_core.h` (`KcStickRepeat`, `kc_stick_repeat`), `wallclock.h` (`wallclock_utc`, `wallclock_offset`, `wallclock_hhmm`), `ui.h` (`ui_button`, `ui_hints`, `UiHint`, `UI_*`), `ime.h`.
- Produces: estado interno do cinema em `ui_kaoscine.c` (usado pelas Tasks 10-14): `KcTab { KC_TAB_MOVIES=0, KC_TAB_SERIES, KC_TAB_LIVE, KC_TAB_SEARCH, KC_TAB_ADDONS, KC_TAB_COUNT }`; `KcView { KC_VIEW_ROOT=0, KC_VIEW_DETAILS, KC_VIEW_STREAMS }`; `g_tab`, `g_focus` (0 conteúdo, 1 sidebar), `g_sideSel` (0..5; 5 = PS4 Cast), `g_view`, `g_confirmExit`; `kc_ui_enter()` reseta `g_tab=KC_TAB_MOVIES`, `g_sideSel=0`, `g_focus=0`, `g_view=KC_VIEW_ROOT`, `g_confirmExit=0`; `kc_ui_show_live()` seta `g_tab=KC_TAB_LIVE, g_sideSel=2, g_focus=0, g_view=KC_VIEW_ROOT`.
- Produces (`main.c`): `PadState` ganha `uint8_t lx[8], ly[8];` preenchidos em `pad_poll` com `d.leftStick.x/y`; `static void pad_stick(const PadState *p, int *x, int *y)` (primeiro pad com `readRc[i]==0`; nenhum → 128,128).

- [ ] **Step 1: Analógico no `main.c`**

Em `pad_poll`, após `memcpy(p->ext[i], d.ext, ...)`: `p->lx[i] = d.leftStick.x; p->ly[i] = d.leftStick.y;`. Adicionar `pad_stick`. No loop, logo após `uint32_t held = ...` e antes do dispatch de `AppMode`:

```c
        if (appMode == MODE_CHOOSE || (appMode == MODE_CINEMA && !player_started())) {
            int sx = 128, sy = 128; pad_stick(&pad, &sx, &sy);
            int d = kc_stick_repeat(&stick, sx, sy, now);
            if (d & KC_DIR_LEFT)  pressed |= ORBIS_PAD_BUTTON_LEFT;
            if (d & KC_DIR_RIGHT) pressed |= ORBIS_PAD_BUTTON_RIGHT;
            if (d & KC_DIR_UP)    pressed |= ORBIS_PAD_BUTTON_UP;
            if (d & KC_DIR_DOWN)  pressed |= ORBIS_PAD_BUTTON_DOWN;
        } else {
            kc_stick_repeat(&stick, 128, 128, now);
        }
```

- [ ] **Step 2: Constantes de layout e helpers de desenho em `ui_kaoscine.c`**

No topo (único lugar): `KC_SIDE_W 300`, `KC_HEAD_X 356`, `KC_HEAD_Y 42`, `KC_HEAD_R 56`, `KC_GRID_TOP 176`, `KC_GRID_COLS 5`, `KC_GRID_ROWS 2`, `KC_POSTER_W 232`, `KC_POSTER_H 348`, `KC_POSTER_GAP_X 30`, `KC_POSTER_GAP_Y 22`, `KC_SIDE_ITEM_H 62`, `KC_SIDE_NAV_Y 176`, `KC_HINTS_Y 1032`. Helpers estáticos: `kc_text_shadow(g,x,y,s,sc,c)` (sombra `KC_INK` +2,+2), `kc_text_center(g,cy,s,sc,c)`, `kc_clip(dst,cap,maxW,sc)` (copia e trunca com ".." via `gfx_text_w`), `kc_fmt_time(sec,out,cap)` (mm:ss ou h:mm:ss), `kc_panel(g,x,y,w,h,r,c)`.

- [ ] **Step 3: Sidebar, cabeçalho, conteúdo vazio e dicas**

- Sidebar (x 0..300, fundo `KC_SIDE`, linha `KC_LINE` em x=299): wordmark em y=54 "KAOS" (`KC_TXT`) + "CINE" (`KC_ACCENT`) em `gfx_text_tr` scale 4 track 2, subtítulo "CINEMA" scale 1 track 6 `KC_DIM`; 5 abas a partir de y=176 (`KC_SIDE_ITEM_H` 62): ícones 24 px desenhados com primitivas (filme: retângulo + furos; série: retângulo + linha de base; TV: retângulo + pé; lupa: círculo + cabo; addon: 3 quadrados + "+") e rótulos "Filmes", "Séries", "TV ao Vivo", "Buscar", "Addons" (scale 3). Aba ativa: fundo `KC_CARD`, barra `KC_ACCENT` 6 px à esquerda, ícone `KC_ACCENT2`, texto `KC_TXT`; inativa: `KC_MUT`. Foco na sidebar (`g_focus==1`) destaca o item `g_sideSel` com borda `KC_ACCENT` 2 px.
- Rodapé (base y=1080-34): relógio `wallclock_hhmm(wallclock_utc() + wallclock_offset(), ...)` (se `wallclock_utc()==0` → "--:--") em `KC_DIM`; item "PS4 Cast" (ícone cast) com separador `KC_LINE`; selecionado quando `g_focus==1 && g_sideSel==5` (borda `KC_BLUE {0x5B,0x8C,0xFF}`).
- Cabeçalho do conteúdo: título da aba (scale 5, `KC_TXT`, em `KC_HEAD_X, KC_HEAD_Y`), subtítulo/contadores em `KC_MUT`; linha de chips de catálogo/bouquet desenhada por cada aba (Tasks 10-14); em `KC_VIEW_ROOT` das abas ainda sem conteúdo (Buscar/Addons nesta tarefa) mostrar cartão central `KC_CARD` 900x220 com mensagem "Em breve" (substituído nas Tasks 13/14).
- Dicas (`ui_hints`, scale 2, `KC_MUT`, alinhado à direita em x=1920-56, y=KC_HINTS_Y): variam por foco/aba; em `g_focus==1`: `ui_button(UI_CROSS,"Abrir")`, `ui_button(UI_CIRCLE,"Voltar")`; na grade: X Abrir, O Voltar, L1/R1 Abas, □ Trocar catálogo, △ Buscar.
- Diálogo de saída (`g_confirmExit`): painel central 620x230 `KC_CARD` com borda `KC_LINE`, título "Sair do aplicativo?" e `ui_hints` X Sim / O Não.

- [ ] **Step 4: Regras de input do shell em `kc_ui_input`**

Ordem: (1) `if (ime_active()) { ime_input(pressed, held, nowUs); return; }` (o teclado da Task 13 consome tudo); (2) `if (g_confirmExit)`: X → `act->kind = KC_ACT_EXIT`, Circle → fecha; retorna; (3) `if (pressed & ORBIS_PAD_BUTTON_OPTIONS) { g_confirmExit = 1; return; }`; (4) foco na sidebar: Up/Down movem `g_sideSel` em 0..5 (wrap); X: `g_sideSel==5` → `act->kind = KC_ACT_TO_CAST`; senão `g_tab = g_sideSel`, `g_focus = 0`, `g_view = KC_VIEW_ROOT`, `kc_tab_enter(g_tab)` (função interna que cada aba preenche nas Tasks 10-14; vazia aqui); Right ou Circle → `g_focus = 0`; (5) foco no conteúdo: L1/R1 trocam aba (`(g_tab + KC_TAB_COUNT ± 1) % KC_TAB_COUNT`, `g_sideSel = g_tab`, `g_view = KC_VIEW_ROOT`, `kc_tab_enter`), exceto quando a view atual trata L1/R1 (detalhe de série/streams, Tasks 12); Circle: `g_view != KC_VIEW_ROOT` → volta um nível (Task 12); senão `act->kind = KC_ACT_TO_CHOOSE`; Left indo para sidebar: `g_view == KC_VIEW_ROOT && (g_tab == KC_TAB_ADDONS || g_tab == KC_TAB_SEARCH)` ou `g_tab` grade com coluna 0 (Task 11) ou chip de bouquet na primeira posição (Task 10) → `g_focus = 1; g_sideSel = g_tab`; demais teclas delegadas a `kc_input_tab(pressed, held, nowUs, act)` (stub por aba nas Tasks 10-14).

- [ ] **Step 5: Commit e verificar no CI**

```bash
git add app/src/ui_kaoscine.c app/src/main.c
git commit -m "feat: KaosCine cinema shell with sidebar, tabs and analog stick"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 10: Aba TV ao Vivo (reuso de canais, EPG, logos e canais grátis)

**Files:**
- Modify: `app/src/ui_kaoscine.c` (aba `KC_TAB_LIVE`), `app/src/ui_kaoscine.h` (se precisar expor algo)

**Interfaces:**
- Consumes: `httpd.h` (`httpd_chan_count`, `httpd_chan_current`, `httpd_chan_get`, `httpd_chan_is_fav`, `httpd_chan_toggle_fav`, `httpd_chan_rail_count`, `httpd_chan_rail_name`, `httpd_chan_rail_select`, `httpd_chan_filter_count`, `httpd_chan_filter_abs`, `httpd_freetv_start`, `httpd_freetv_status`), `httpd_channels.h` (`httpd_chan_has_logos`), `epg.h` (`epg_loaded`, `epg_now_next`, `EpgProgramme`), `logo.h` (`logo_draw`), `kc_addons.h`? não.
- Produces: estado `g_tvRail`, `g_tvInChannels`, `g_tvSel`, `g_tvScroll`, `g_tvRailSel` (índice no rail de bouquets); `kc_ui_show_live()` real; helper interno de toast `kc_toast(const char *msg, uint64_t nowUs)` (guarda `g_toast[128]` + `g_toastUntil = nowUs + 3000000ULL`; desenhado em `kc_ui_draw` como pílula central inferior `KC_CARD` com borda `KC_LINE`, texto `KC_TXT` scale 2, enquanto `nowUs < g_toastUntil`).

- [ ] **Step 1: Estado e entrada**

- `kc_tab_enter(KC_TAB_LIVE)`: se `g_tvRailSel` inválido → 0; `httpd_chan_rail_select(g_tvRailSel)`; se `httpd_chan_count() == 0` → `g_tvInChannels = 0` (mostra vazio); `g_tvSel = 0; g_tvScroll = 0`.
- Bouquet rail (chips no cabeçalho, como mockup 09): `n = httpd_chan_rail_count()`; Left/Right movem `g_tvRailSel`; ao mudar: `httpd_chan_rail_select(g_tvRailSel)` e `g_tvSel = 0`; X no rail → `g_tvInChannels = 1`; Up a partir da lista de canais volta ao rail (`g_tvInChannels = 0`); Left no primeiro chip → sidebar. **Quadrado no rail ou com lista vazia** → `httpd_freetv_start("")` (0 → toast "Carregando canais grátis...", 1 → "Lista já carregando", -1 → "Sem rede: não dá para carregar canais grátis").
- Lista de canais (`g_tvInChannels`): `n = httpd_chan_filter_count()`; Up/Down movem `g_tvSel` (wrap); rolagem mantém foco visível (janela de 7 linhas, `g_tvScroll` clampado); X → `act->kind = KC_ACT_PLAY_IPTV; act->chan = httpd_chan_filter_abs(g_tvSel)`; Quadrado → `httpd_chan_toggle_fav(abs)` + toast "Adicionado aos favoritos"/"Removido dos favoritos"; Círculo → `g_tvInChannels = 0`; L2/R2 → bouquet anterior/próximo (pula bouquets vazios? não: só muda `g_tvRailSel` com wrap e `httpd_chan_rail_select`).
- `kc_ui_show_live()`: `g_tab = KC_TAB_LIVE; g_sideSel = 2; g_focus = 0; g_view = KC_VIEW_ROOT; g_tvInChannels = 1; g_tvRailSel = 0;` e `kc_tab_enter(KC_TAB_LIVE)`.

- [ ] **Step 2: Desenho da aba**

- Cabeçalho: "TV ao Vivo" + chips dos bouquets (rail) até caberem na largura `1920-356-56` (o selecionado em `KC_ACCENT` com texto branco; demais `KC_CARD` com `KC_TXT`); à direita "L2 R2 bouquet".
- Lista (x=356, topo 168, largura até 1864): linhas de 76 px (gap 8): número (`abs+1`, `KC_DIM`), logo 56x56 via `logo_draw(g, abs, x, y, 56, 56)` se `httpd_chan_has_logos()` (senão quadrado `KC_CARD_HI` com inicial), nome (scale 3, `KC_TXT`, largura 330), programa atual via `epg_now_next(abs, wallclock_utc(), &on, &nx)` ("Título  HH:MM–HH:MM" ou vazio; `KC_MUT`), à direita selos `FAV` (`KC_GOLD`) se `httpd_chan_is_fav(abs)` e `LIVE` (`KC_GREEN`) se `abs == httpd_chan_current()`; foco: fundo `KC_CARD` + barra `KC_ACCENT` 6 px à esquerda; canal ao vivo atual com bolinha `KC_GREEN`.
- Faixa EPG inferior (quando `epg_loaded()` e há canal focado): painel `KC_CARD` 118 px de altura em `y=1080-86-118`, ícone TV em `KC_ACCENT2`, linha "Agora  HH:MM–HH:MM  Título" (scale 3, `KC_TXT`) e "Depois  HH:MM  Título" (scale 2, `KC_MUT`), barra de progresso `KC_ACCENT` com `pct = (now - start) * 100 / (stop - start)` clampado 0..100.
- Vazio (`httpd_chan_count()==0`): cartão central 900x260 `KC_CARD`: "Nenhum canal carregado" (scale 4), "Pressione Quadrado para carregar canais grátis (Tunísia, documentários e desenhos)" (scale 2, `KC_MUT`), status de `httpd_freetv_status` (busy → `KC_TXT`, senão `KC_MUT`/`KC_GOLD`).
- Dicas: rail: X Abrir, □ Canais grátis, L2/R2 bouquet; canais: X Assistir, □ Favorito, O Bouquets, L2/R2 bouquet.

- [ ] **Step 3: Commit e verificar no CI**

```bash
git add app/src/ui_kaoscine.c app/src/ui_kaoscine.h
git commit -m "feat: KaosCine Live TV tab reusing channels, EPG and logos"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 11: Grade e catálogos (Filmes e Séries)

**Files:**
- Modify: `app/src/ui_kaoscine.c` (abas `KC_TAB_MOVIES`/`KC_TAB_SERIES`, grade, respostas `KC_REQ_CATALOG`)

**Interfaces:**
- Consumes: `kc_addons.h` (`kc_catalog_refs`, `kc_catalog_ref_t`, `kc_request_catalog`, `kc_poll_reply`, `kc_reply_t`, `KC_REQ_CATALOG`, `kc_addon_at`, `kc_addon_count`, `kc_addon_online`), `kc_json.h` (`kc_catalog_parse`), `kc_core.h` (`kc_grid_move`, `kc_grid_window`), `posters.h` (`poster_tick`, `poster_draw`), `kc_model.h` (`kc_meta_t`, `KC_MAX_METAS`).
- Produces: estado `g_refs[32]`, `g_nrefs`, `g_refSel`, `g_batch` (lote atual), `g_loading`, `g_metas[KC_MAX_METAS]`, `g_nmetas`, `g_col`, `g_row`, `g_scrollRow`, `g_err[160]`; `kc_ui_tick` consome respostas; `kc_ui_open_details(const kc_meta_t *m)` (stub nesta tarefa: toast "Detalhes em breve"; real na Task 12).

- [ ] **Step 1: Carregar catálogos e pedir a primeira página**

- `kc_tab_enter(tab)` para MOVIES/SERIES: `g_nrefs = kc_catalog_refs(type, g_refs, 32)` (`type = "movie"`/`"series"`); `g_refSel = 0`; zera grade/erro; se `g_nrefs > 0` → `kc_load_catalog()`; se 0 → `g_loading = 0` (vazio: "Nenhum addon ativo — abra Addons e adicione um manifest.json" quando `kc_addon_count()==0`, ou "Nenhum catálogo de filmes/séries nos addons ativos").
- `kc_load_catalog()`: `g_batch = kc_request_catalog(ref.addonIdx, ref.type, ref.id, NULL, 0)`; `g_loading = g_batch > 0`; `g_nmetas = 0; g_col = g_row = g_scrollRow = 0; g_err[0] = 0`; se `g_batch == 0` → `g_err = "Addon offline ou sem manifest"`.
- Em `kc_ui_tick(nowUs)` (chamada todo frame em `MODE_CINEMA`): `poster_tick()`; drena `while (kc_poll_reply(&r))`; para `KC_REQ_CATALOG` com `r.batch == g_batch`: se `r.ok`: `kc_catalog_parse((char*)r.body, r.len, g_metas, KC_MAX_METAS, &n)`; ok → `g_nmetas = n; g_err[0] = 0` (vazio: "Nenhum título neste catálogo"); falha → `g_err = "Resposta inválida do addon"`; se `!r.ok` → `g_err = "Falha ao carregar o catálogo (addon offline?)"`; se `r.last` → `g_loading = 0`; `free(r.body)`. Respostas de outros lotes/tipos: ignorar (`free` do body). Respostas `KC_REQ_MANIFEST`/outras: apenas `free` (Tasks 13/14 tratam as suas).
- Troca de catálogo: `g_refSel = (g_refSel + 1) % g_nrefs` (Square ou R2; L2 = -1) → `kc_load_catalog()`.

- [ ] **Step 2: Navegação e desenho da grade**

- Input (foco conteúdo, `g_view == KC_VIEW_ROOT`): D-Pad chama `kc_grid_move(&g_col, &g_row, dx, dy, KC_GRID_COLS, g_nmetas)`; `g_scrollRow = kc_grid_window(g_row, g_scrollRow, KC_GRID_ROWS)`; Left com `g_col == 0` (e sem movimento) → sidebar; X com `g_nmetas > 0` → `kc_ui_open_details(&g_metas[g_row*KC_GRID_COLS + g_col])`; Triângulo → `g_tab = KC_TAB_SEARCH; g_sideSel = 3; g_view = KC_VIEW_ROOT; kc_tab_enter(KC_TAB_SEARCH)` + abrir teclado (Task 13; nesta tarefa só troca de aba).
- Desenho: cabeçalho com título "Filmes"/"Séries" e chips de catálogo (`g_refs[i].name` com o addon: `"Em alta"`; selecionado `KC_ACCENT`; à direita "L2 R2 trocar catálogo").
- Grade em `KC_HEAD_X, KC_GRID_TOP`: célula `col*262`, `row*420` (pôster 232x348 + 11 px + título 2 linhas scale 2); pôster: `poster_draw(g, x, y, 232, 348, m->poster)`; se 0 → placeholder `gfx_round(g, x, y, 232, 348, 14, KC_CARD_HI)` + inicial de `m->name` (scale 8, `KC_MUT`) centralizada + nome do título em 2 linhas (scale 2, `KC_TXT`) por cima da base; foco: anel `KC_ACCENT` 4 px ao redor do pôster (expandido 5 px) e título abaixo em `KC_TXT`; sem foco: título `KC_MUT`. Título abaixo: 2 linhas, quebra por largura (helper `kc_wrap2(dst, cap, src, maxW, sc)`), `kc_clip` se ainda estourar.
- Estado carregando: "Carregando catálogo..." (scale 3, `KC_MUT`) centralizado + spinner de 3 pontos animado por `nowUs`; erro: cartão central `KC_CARD` com `g_err` (scale 3, `KC_TXT`) e dica "Círculo  Voltar   L2/R2  Trocar catálogo"; vazio: cartão com a mensagem do Step 1.
- Indicador de rolagem: barra fina `KC_LINE` à direita da grade com polegar `KC_ACCENT` proporcional (`g_scrollRow / totalRows`).

- [ ] **Step 3: Commit e verificar no CI**

```bash
git add app/src/ui_kaoscine.c
git commit -m "feat: KaosCine catalog grid with poster cache and addon replies"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 12: Detalhes, episódios, streams, player cinema e HUD

**Files:**
- Modify: `app/src/kc_core.h`, `app/src/kc_core.c` (`kc_url_host`), `tests/host/test_kc_core.c`
- Modify: `app/src/kc_addons.h`, `app/src/kc_addons.c` (`kc_addons_stream_capable`)
- Modify: `app/src/ui_kaoscine.h` (`KcAction.title`, `kc_ui_note_play`)
- Modify: `app/src/ui_kaoscine.c` (detalhes, temporadas/episódios, streams, HUD cinema, tela de conexão)
- Modify: `app/src/main.c` (título do player, controles do player cinema, HUD/connecting/erro/buffering)

**Interfaces:**
- Consumes: `kc_addons.h` (`kc_request_meta`, `kc_request_streams`, `kc_poll_reply`, `KC_REQ_META`, `KC_REQ_STREAMS`, `kc_addon_for_resource`, `kc_addon_at`, `kc_addon_count`, `kc_addon_online`), `kc_json.h` (`kc_meta_parse`, `kc_streams_parse`), `kc_core.h` (`kc_episode_id`, `kc_url_host`), `player.h` (`player_progress`, `player_is_paused`, `player_buffering`, `player_buffer_pct`, `player_video_info`, `player_opening`), `httpd.h` (`httpd_chan_get`, `httpd_chan_current`), `ui.h` (`ui_hints`, `UI_*`).
- Produces:
  - `kc_core.h`: `int kc_url_host(const char *url, char *out, int cap);` (0 ok, -1 inválido/overflow) — host[:porta] de URL `http(s)://`, sem userinfo/caminho/query; usado para exibir addon/stream sem vazar caminho/token.
  - `kc_addons.h`: `int kc_addons_stream_capable(const char *type, const char *id, int *out, int max);` (índices de addons habilitados e validados com `kc_manifest_has(m,"stream",type,id)`, sob o mutex do store).
  - `ui_kaoscine.h`: `typedef struct { int kind; char url[KC_URL_MAX]; int chan; char title[160]; } KcAction;` e `void kc_ui_note_play(const char *title);` (copia para `g_playTitle[200]`, usado pelo HUD cinema).
  - `main.c`: `static char cinemaSpec[KC_URL_MAX];` (último stream cinema pedido, para "Tentar de novo" no cartão de erro).

- [ ] **Step 1: `kc_url_host` + teste**

Adicionar em `kc_core.h/.c` e ao final de `test_kc_core.c`:

```c
    CHECK(kc_url_host("https://img.example/x/manifest.json", out, sizeof out) == 0 && strcmp(out, "img.example") == 0);
    CHECK(kc_url_host("HTTP://H.Example:7000/addon/manifest.json?t=1", out, sizeof out) == 0 && strcmp(out, "H.Example:7000") == 0);
    CHECK(kc_url_host("https://user:pw@host/a", out, sizeof out) == 0 && strcmp(out, "host") == 0);
    CHECK(kc_url_host("ftp://h/x", out, sizeof out) == -1);
    CHECK(kc_url_host("https:///x", out, sizeof out) == -1);
    CHECK(kc_url_host("https://h/a", out, 3) == -1);
    CHECK(kc_url_host(NULL, out, sizeof out) == -1);
```

Regra: exige `http://` ou `https://` (case-insensitive); autoridade = até `/`, `?` ou `#`; se houver `@`, pega depois do último `@`; vazia → -1; não cabe em `cap` (inclui NUL) → -1.

- [ ] **Step 2: `kc_addons_stream_capable`**

```c
int kc_addons_stream_capable(const char *type, const char *id, int *out, int max) {
    int n = 0;
    lock_store();
    for (int i = 0; i < g_n && n < max; i++)
        if (g_addons[i].enabled && g_manOk[i] && kc_manifest_has(&g_man[i], "stream", type, id))
            out[n++] = i;
    unlock_store();
    return n;
}
```

- [ ] **Step 3: Estado de detalhes/streams e abertura em `ui_kaoscine.c`**

Estado (tudo `static`, nada grande em pilha — `kc_meta_detail_t` tem ~330 KB):

```c
static kc_meta_detail_t g_detail, g_detailTmp;
static int g_detailLoading, g_detailBatch;
static char g_detailErr[160];
static int g_seasons[64], g_nseasons, g_season;
static int g_epSel, g_epScroll;
static kc_stream_t g_streams[KC_MAX_STREAMS], g_streamTmp[KC_MAX_STREAMS];
static int g_nstreams, g_streamSel, g_streamScroll, g_streamLoading, g_streamBatch;
static int g_streamIgnored, g_streamFailed, g_streamNAddons;
static char g_streamErr[160], g_streamLabel[200], g_streamId[KC_ID_MAX], g_streamType[16];
static char g_playTitle[200];
```

- `kc_ui_open_details(const kc_meta_t *m)` (substitui o stub da Task 11):
  `memset(&g_detail, 0, sizeof g_detail); g_detail.meta = *m; g_view = KC_VIEW_DETAILS; g_detailLoading = 0; g_detailBatch = 0; g_detailErr[0] = 0; g_nseasons = 0; g_season = 0; g_epSel = g_epScroll = 0;`
  `int ai = kc_addon_for_resource("meta", m->type, m->id);` se `ai >= 0`: `g_detailBatch = kc_request_meta(ai, m->type, m->id); g_detailLoading = g_detailBatch > 0;`.
- `kc_build_seasons()`: coleta `v.season` distintos de `g_detail.videos[0..nvideos)` em ordem crescente em `g_seasons[64]` (insere ordenado, sem duplicar); zera `g_season/g_epSel/g_epScroll`.
- `kc_season_eps(int *out, int max)`: devolve índices `k` de `g_detail.videos[k]` cujo `season == g_seasons[g_season]`.
- `kc_open_streams(const char *id, const char *label)`: `g_view = KC_VIEW_STREAMS; g_nstreams = 0; g_streamSel = 0; g_streamScroll = 0; g_streamIgnored = 0; g_streamFailed = 0; g_streamErr[0] = 0; g_streamBatch = 0; g_streamLoading = 0;` copia `label`/`id`/`g_detail.meta.type`; `int idxs[KC_MAX_ADDONS]; int n = kc_addons_stream_capable(g_streamType, id, idxs, KC_MAX_ADDONS); g_streamNAddons = n;`
  - `n == 0` → `g_streamErr = "Nenhum addon ativo oferece streams para este título"`;
  - senão `g_streamBatch = kc_request_streams(g_streamType, id, idxs, n); g_streamLoading = g_streamBatch > 0; if (!g_streamBatch) g_streamErr = "Addon offline ou sem manifest";`.
- `kc_ui_note_play(title)`: `snprintf(g_playTitle, sizeof g_playTitle, "%s", title && title[0] ? title : "Reproduzindo")`.

- [ ] **Step 4: Respostas `KC_REQ_META`/`KC_REQ_STREAMS` em `kc_ui_tick`**

No `while (kc_poll_reply(&r))` (mantendo o que a Task 11 já faz para catálogo e ignorando os demais):

- `KC_REQ_META` com `g_detailBatch > 0 && r.batch == g_detailBatch`:
  - `r.ok`: se `kc_meta_parse((char*)r.body, r.len, &g_detailTmp) == 0`: guarda `kc_meta_t fb = g_detail.meta; g_detail = g_detailTmp;` e preenche campos vazios de `g_detail.meta` com `fb` (`name`, `poster`, `background`, `description`, `releaseInfo`, `runtime`, `genres`/`ngenres`, `imdbRating`); `kc_build_seasons()`; senão `g_detailErr = "Detalhes indisponíveis (resposta inválida)"`.
  - `!r.ok` → `g_detailErr = "Detalhes indisponíveis (addon offline)"` (mantém dados do catálogo e o fallback de streams com id puro).
  - `r.last` → `g_detailLoading = 0`; `free(r.body)`.
- `KC_REQ_STREAMS` com `g_streamBatch > 0 && r.batch == g_streamBatch`:
  - `r.ok`: `kc_streams_parse((char*)r.body, r.len, r.addonIdx, g_streamTmp, KC_MAX_STREAMS, &cnt, &ign)`; se ok: copia até `KC_MAX_STREAMS - g_nstreams` para `g_streams[g_nstreams++]` e soma `g_streamIgnored += ign`; se falhar `g_streamFailed++`.
  - `!r.ok` → `g_streamFailed++`.
  - `r.last`: `g_streamLoading = 0`; se `g_nstreams == 0`: `g_streamErr = g_streamFailed > 0 ? "Falha ao buscar streams (addon offline?)" : "Nenhum link direto disponível (torrents/P2P são ignorados)"`; `free(r.body)`.
- Ignorar (e `free`) respostas de batches antigos (`r.batch != g_streamBatch`).

- [ ] **Step 5: Input e desenho de detalhes e streams**

Shell: ajustar `kc_input_tab`/shell para que L1/R1 só troquem de aba quando `g_view == KC_VIEW_ROOT`; fora da raiz, L1/R1 vão para `kc_input_tab`. Circle com `g_view != KC_VIEW_ROOT` chama `kc_view_back()`: `KC_VIEW_STREAMS → KC_VIEW_DETAILS`; `KC_VIEW_DETAILS → KC_VIEW_ROOT`. O input/desenho de `KC_VIEW_DETAILS`/`KC_VIEW_STREAMS` vale para qualquer aba que abriu o detalhe (inclusive Buscar, Task 13): tratar antes do dispatch por aba, não dentro de `KC_TAB_MOVIES`/`KC_TAB_SERIES`. Em `kc_open_streams`, se `g_detail.meta.type` estiver vazio, usar `"movie"`/`"series"` conforme a aba de origem (`g_tab == KC_TAB_SERIES ? "series" : "movie"`).

Detalhes (input):
- Filme (`strcmp(meta.type,"series") != 0`) ou série sem `videos[]`: X → `kc_open_streams(meta.id, meta.name)` (série sem vídeos: fallback "Buscar streams" com id puro).
- Série com vídeos: Left/Right/L1/R1 trocam `g_season` com wrap (`(g_season ± 1 + g_nseasons) % g_nseasons`), zeram `g_epSel/g_epScroll`; Up/Down movem `g_epSel` entre os episódios da temporada (wrap, `kc_season_eps`), `g_epScroll` mantém o foco visível em janela de 7 linhas; X no episódio `v`: id = `v.id[0] ? v.id : kc_episode_id(meta.id, v.season, v.episode, buf, sizeof buf)`; label = `"<meta.name>  T<season>E<episode>"`; `kc_open_streams(id, label)`.

Detalhes (desenho), coordenadas a partir de `KC_HEAD_X`:
- Pôster grande à esquerda: `poster_draw(g, 356, 176, 300, 450, meta.poster)`; se 0, placeholder `KC_CARD_HI` com inicial + título.
- À direita (x=700, largura até 1864): título em `kc_wrap2`/`kc_clip` (scale 5, `KC_TXT`); linha de meta `releaseInfo · gêneros · nota` (scale 2, `KC_MUT`); sinopse com quebra em várias linhas (`kc_wrap_lines(out, maxLines, src, maxW, scale)` helper local, até 12 linhas, scale 2, `KC_MUT`); `g_detailErr` em `KC_GOLD` quando presente; `"Carregando detalhes..."` enquanto `g_detailLoading`.
- Filme/fallback: chip `ui_hint` "X  Assistir" (fundo/pílula `KC_ACCENT` ou dica no rodapé).
- Série com vídeos: linha de chips de temporada (`"Temporada N"`, atual `KC_ACCENT` texto branco, demais `KC_CARD` texto `KC_MUT`), dica "◀ ▶  Temporada"; lista de episódios abaixo (y=470, linhas de 64 px + 8, 7 visíveis, a partir de `g_epScroll`): selo `T1E2` em `KC_ACCENT`, título do episódio em `KC_TXT` (clip), foco = fundo `KC_CARD` + barra `KC_ACCENT` 6 px à esquerda; vazio da temporada → "Nenhum episódio nesta temporada".
- Dicas (`ui_hints` em `KC_HINTS_Y`, alinhadas à direita): filme: X Assistir, O Voltar; série: X Assistir episódio, ◀▶ Temporada, O Voltar; sem vídeos: X Buscar streams, O Voltar.

Streams (input):
- Up/Down movem `g_streamSel` (wrap em `g_nstreams`), `g_streamScroll` mantém foco visível (7 linhas); X → `act->kind = KC_ACT_PLAY_CINEMA; snprintf(act->url, sizeof act->url, "%s", g_streams[g_streamSel].url); snprintf(act->title, sizeof act->title, "%s", g_streamLabel);`; Circle → `kc_view_back()`.

Streams (desenho):
- Cabeçalho: título "Streams" (shell) e subtítulo `g_streamLabel` (clip) + contagem `"N links diretos"` quando carregado.
- `g_streamLoading`: spinner de 3 pontos + `"Buscando streams em N addons..."` (scale 3, `KC_MUT`).
- `g_streamErr[0]`: cartão central 1000x220 `KC_CARD` com a mensagem (scale 3, `KC_TXT`) + dica `ui_hints` (O Voltar / L2/R2 nada).
- Lista (x=356, y=176, largura até 1864, linhas de 96 px + 10, 7 visíveis): cartão `KC_CARD` (foco: `KC_CARD_HI` + borda `KC_ACCENT` 3 px + barra esquerda 6 px); linha 1: nome do addon (`kc_addon_at(st->addonIdx)->name` ou "Addon", scale 2, `KC_MUT`) + selo `"Direto"` (`KC_GREEN`) + host à direita via `kc_url_host(st->url, host, sizeof host)` (scale 2, `KC_DIM`); linha 2: `st->title` (ou `st->name` ou "Stream", scale 3, `KC_TXT`, clip); linha 3: `st->description` (scale 2, `KC_MUT`, clip) se existir.
- Dicas: X Assistir, O Voltar.

- [ ] **Step 6: HUD cinema e tela de conexão em `ui_kaoscine.c`**

- `kc_hud_draw(Gfx *g, int origin, uint64_t nowUs)`:
  - `int W = g->width, H = g->height;` fundo: `gfx_rect_a(g, 0, H - 210, W, 210, KC_INK, 150); gfx_rect_a(g, 0, H - 140, W, 140, KC_INK, 170);`.
  - Título: `origin == KC_ORIGIN_IPTV` → `httpd_chan_get(httpd_chan_current(), title, sizeof title, NULL, 0)` (fallback "TV ao Vivo"); senão `g_playTitle`; clipado para `W - 160`, scale 4, `KC_TXT`, com sombra (`kc_text_shadow` em `(80, H - 190)`).
  - Estado (y = `H - 128`): bolinha + texto: pausado → "Pausado" `KC_GOLD`; IPTV → "AO VIVO" `KC_GREEN`; senão "Reproduzindo" `KC_TXT` (scale 3).
  - Qualidade: `player_video_info(&vw,&vh,&vhw)` → `"1080p HW"`/`"720p SW"` (scale 2, `KC_MUT`) após o estado.
  - Dicas à direita em `y = H - 128`, `ui_hints(..., align 2 em x = W - 80, scale 2, KC_MUT)`: IPTV → `X Pausar/Continuar`, `O Parar`, `▲▼ Canal`, `□ Favorito`, `OPTIONS Mais`; cinema → `X Pausar/Continuar`, `O Parar`, `◀▶ 15s`, `L1 -60s`, `R1 +60s`, `OPTIONS Mais`.
  - Barra (y = `H - 70`, x=80, w=`W - 160`, h=8): `player_progress(&cur, &dur)`; se `dur > 0`: trilho `KC_LINE`, preenchimento `KC_ACCENT` proporcional, alça `KC_TXT` r=10 + centro `KC_ACCENT` r=4; tempos `kc_fmt_time(cur)` (esquerda) e `kc_fmt_time(dur)` (direita) em `y = H - 50`, scale 3 (`KC_TXT`/`KC_MUT`, sombra). Se `dur <= 0 && !player_opening()`: barra toda `KC_ACCENT` + "AO VIVO" `KC_GREEN` sob a barra.
  - Bufferizando: se `player_buffering()`: pílula central 560x150 em `(W-560)/2, (H-150)/2 - 40`: `gfx_round_a(..., 22, KC_CARD, 245)` + contorno `KC_LINE` (`gfx_round` 2 px maior por trás ou 4 retângulos finos), texto `"Bufferizando  %d%%"` (`player_buffer_pct()`, scale 4, `KC_TXT`) e mini-barra `KC_ACCENT` proporcional.
- `kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs)`:
  - `gfx_clear(g, KC_BG)`; wordmark "KAOS" (`KC_TXT`) + "CINE" (`KC_ACCENT`) centralizado em `y = 280` (scale 6, track 3); cartão central 820x250 `KC_CARD` raio 24: "Conectando ao stream..." (scale 4, `KC_TXT`), `status` clipado (scale 2, `KC_MUT`), 3 pontos animados (`(nowUs / 300000ULL) % 3`, `KC_ACCENT`/`KC_LINE`); rodapé `ui_hints` centralizado: `O Cancelar`.

- [ ] **Step 7: `main.c` — player cinema, HUD, erro, buffering e conexão**

1. Declarar `static char cinemaSpec[KC_URL_MAX];` junto das variáveis do loop (ou no topo do arquivo) e usar em `KC_ACT_PLAY_CINEMA`:
   ```c
   if (act.kind == KC_ACT_PLAY_CINEMA) {
       snprintf(cinemaSpec, sizeof cinemaSpec, "%s", act.url);
       kc_ui_note_play(act.title);
       player_clear_error();
       playbackOrigin = PLAYBACK_CINEMA; everDrew = 0; reconnecting = 0; reconnects = 0;
       player_play_async(act.url); hudUntil = now + 5000000ULL;
   }
   ```
2. Cartão de erro (bloco `if (!player_started() && player_error_message()[0] && pressed)`): para `appMode == MODE_CINEMA`, X tenta de novo com `playbackOrigin == PLAYBACK_IPTV` → URL do canal atual (`httpd_chan_get(httpd_chan_current(), NULL, 0, url, sizeof url)`) e senão `cinemaSpec`, mantendo `playbackOrigin`; Circle fecha (`player_clear_error()`). `draw_error_card` ganha `int cinema`: em cinema usa `ui_error_card(&g, "Não foi possível reproduzir", msg, {UI_CROSS "Tentar de novo", UI_CIRCLE "Fechar"}, 2)`; chamada vira `draw_error_card(&g, appMode == MODE_CINEMA && playbackOrigin != PLAYBACK_CAST)`.
3. Controles do player cinema (logo após o bloco genérico `if (player_started() && pressed) { ... }`, antes do Triângulo):
   ```c
   if (player_started() && playbackOrigin == PLAYBACK_CINEMA) {
       if (player_can_seek()) {
           if (pressed & ORBIS_PAD_BUTTON_LEFT)  player_seek_relative(-15.0);
           if (pressed & ORBIS_PAD_BUTTON_RIGHT) player_seek_relative(+15.0);
           if (pressed & ORBIS_PAD_BUTTON_L1)    player_seek_relative(-60.0);
           if (pressed & ORBIS_PAD_BUTTON_R1)    player_seek_relative(+60.0);
       }
       pressed &= ~(ORBIS_PAD_BUTTON_LEFT | ORBIS_PAD_BUTTON_RIGHT |
                    ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1 | ORBIS_PAD_BUTTON_TRIANGLE);
   }
   ```
   No bloco genérico, o `notify("Restarted from the beginning")` do Quadrado vira `notify(playbackOrigin == PLAYBACK_CINEMA ? "Reiniciado do início" : "Restarted from the beginning")`; o Circle (stop) continua igual (UI fica na lista de streams).
4. Saída por Triângulo: `if (appMode == MODE_CAST && (pressed & ORBIS_PAD_BUTTON_TRIANGLE)) { player_stop(); running = 0; break; }`.
5. Tela de conexão (`else if (!everDrew)` dentro de `player_started()`): se `appMode == MODE_CINEMA` → `kc_connecting_draw(&g, player_status(), now);` senão o cartão atual.
6. Buffering (`if (everDrew && player_buffering())`): manter o `hudUntil = ...`; desenhar o painel genérico só quando `appMode != MODE_CINEMA` (no cinema o HUD desenha a pílula).
7. HUD (`if (!guideOpen && !frozen && (!everDrew || player_is_paused() || sceKernelGetProcessTime() < hudUntil))`):
   ```c
   if (playbackOrigin == PLAYBACK_CINEMA) kc_hud_draw(&g, KC_ORIGIN_CINEMA, now);
   else if (playbackOrigin == PLAYBACK_IPTV && appMode == MODE_CINEMA) kc_hud_draw(&g, KC_ORIGIN_IPTV, now);
   else draw_hud(&g, playbackOrigin);
   player_request_bar_clear();
   ```
   `draw_hud` legado continua existindo e atende `PLAYBACK_CAST` (não remover).
8. `PLAYBACK_IPTV` no cinema mantém guia (Down) e banner de canal atuais (`draw_channel_guide`/`draw_channel_banner`); L1/R1 canal e L2/R2 bouquet continuam no bloco IPTV existente (que só roda para `playbackOrigin == PLAYBACK_IPTV`).

- [ ] **Step 8: Commit e verificar no CI**

```bash
git add app/src/kc_core.c app/src/kc_core.h tests/host/test_kc_core.c app/src/kc_addons.c app/src/kc_addons.h app/src/ui_kaoscine.h app/src/ui_kaoscine.c app/src/main.c
git commit -m "feat: KaosCine details, episodes, streams, cinema player HUD"
git push kaos main
```

Esperado: `pkg-linux` verde (testes host incluem `kc_url_host`).

---

### Task 13: Busca com teclado na tela

**Files:**
- Modify: `app/src/ui_kaoscine.c` (aba `KC_TAB_SEARCH`, grade compartilhada, teclado)

**Interfaces:**
- Consumes: `ime.h` (`ime_open`, `ime_active`, `ime_poll`, `ime_draw`, `ime_input` via shell), `kc_addons.h` (`kc_addons_search_capable`, `kc_request_search`, `KC_REQ_SEARCH`), `kc_json.h` (`kc_catalog_parse`), `kc_core.h` (`kc_grid_move`, `kc_grid_window`), `posters.h`.
- Produces: estado `g_searchQuery[128]`, `g_searchResults[KC_MAX_METAS]`, `g_nsearch`, `g_searchCol`, `g_searchRow`, `g_searchScrollRow`, `g_searchLoading`, `g_searchBatch`, `g_searchNAddons`, `g_searchFailed`, `g_searchErr[160]`, `g_searchKb` (1 enquanto o teclado da busca está aberto); helpers internos `kc_grid_nav`/`kc_grid_draw` (refatorar a grade de catálogo da Task 11 para usá-los também); `kc_ui_start_search(void)`.

- [ ] **Step 1: Refatorar a grade em helpers compartilhados**

Extrair da Task 11:
- `static int kc_grid_nav(uint32_t pressed, int count, int *col, int *row, int *scrollRow)` — aplica D-Pad com `kc_grid_move` + `kc_grid_window` (linhas visíveis 2); devolve 1 se houve movimento; zera `*col`/`*row`/`*scrollRow` para 0 se `count <= 0`.
- `static void kc_grid_draw(Gfx *g, const kc_meta_t *metas, int n, int col, int row, int scrollRow, uint64_t nowUs)` — desenha a grade (pôsteres via `poster_draw`, placeholder, foco, títulos em 2 linhas, indicador de rolagem, spinner quando `nowUs`).
Usar nos dois lugares (catálogo e busca) para não divergir.

- [ ] **Step 2: Estado e execução da busca**

- `kc_ui_start_search(void)`: `ime_open("Buscar", g_searchQuery, 64); g_searchKb = 1;` (não bloqueia; `g_searchKb` cobre teclado na tela e IME nativo).
- `kc_search_run(void)`:
  ```c
  int idxs[KC_MAX_ADDONS];
  int n = kc_addons_search_capable(idxs, KC_MAX_ADDONS);
  g_searchNAddons = n; g_nsearch = 0; g_searchCol = g_searchRow = g_searchScrollRow = 0;
  g_searchFailed = 0; g_searchErr[0] = 0; g_searchBatch = 0; g_searchLoading = 0;
  if (n == 0) { snprintf(g_searchErr, sizeof g_searchErr, "Nenhum addon ativo tem catálogo de busca. Adicione um addon com busca na aba Addons."); return; }
  g_searchBatch = kc_request_search(g_searchQuery, idxs, n);
  g_searchLoading = g_searchBatch > 0;
  if (!g_searchBatch) snprintf(g_searchErr, sizeof g_searchErr, "Addons offline ou sem manifest");
  ```
- `kc_tab_enter(KC_TAB_SEARCH)`: zera `g_searchErr`; mantém `g_searchQuery` e resultados anteriores (voltar à aba não perde a busca); não dispara rede.
- Em `kc_ui_tick(nowUs)`: drenar o teclado da busca quando `g_searchKb && !g_addonAdding` (o teclado de addons é tratado na Task 14): `int ir = ime_poll(buf, sizeof buf);`
  - `1`: `g_searchKb = 0`; copia `buf` para `g_searchQuery` (trim de espaços nas pontas); vazio → `g_searchErr = "Digite um título para buscar"`, `g_nsearch = 0`; senão `kc_search_run()`.
  - `-1`: `g_searchKb = 0` (volta à busca anterior). `0`: nada.
- Respostas `KC_REQ_SEARCH` com `g_searchBatch > 0 && r.batch == g_searchBatch`:
  - `r.ok`: `kc_catalog_parse((char*)r.body, r.len, g_searchTmp, KC_MAX_METAS, &cnt)` (static `kc_meta_t g_searchTmp[KC_MAX_METAS]`); ok → anexa a `g_searchResults` até `KC_MAX_METAS`, pulando itens cujo `id`+`type` já exista; falha → `g_searchFailed++`.
  - `!r.ok` → `g_searchFailed++`.
  - `r.last`: `g_searchLoading = 0`; se `g_nsearch == 0`: `g_searchErr = (g_searchFailed > 0 && g_searchFailed == g_searchNAddons) ? "Falha na busca (addons offline?)" : "Nenhum resultado encontrado"`; `free(r.body)`.
  - Ignorar (e `free`) batches antigos.

- [ ] **Step 3: Input da aba**

- Raiz (`g_view == KC_VIEW_ROOT`), teclado fechado:
  - X ou Triângulo → `kc_ui_start_search()`.
  - Quadrado → limpa busca: `g_searchQuery[0] = 0; g_nsearch = 0; g_searchErr[0] = 0; g_searchLoading = 0; g_searchBatch = 0;`.
  - Se `g_nsearch > 0`: D-Pad navega com `kc_grid_nav`; X abre `kc_ui_open_details(&g_searchResults[g_searchRow * KC_GRID_COLS + g_searchCol])`; Left com `g_searchCol == 0` e sem movimento → sidebar (`g_focus = 1; g_sideSel = g_tab`).
  - Se `g_nsearch == 0`: Left → sidebar.
- Teclado aberto: o shell já chama `ime_input` e retorna (Task 9); `kc_ui_draw` chama `ime_draw(g, nowUs)` por último quando `ime_active()` (sobre qualquer tela do cinema, inclusive Addons da Task 14), antes do toast.

- [ ] **Step 4: Desenho da aba**

- Cabeçalho (shell desenha o título "Buscar"): subtítulo `"%d resultado(s) para \"%s\""` (clip) quando há busca; senão "Busque em todos os addons com catálogo de busca".
- Campo de busca: cartão `(356, 150, 1508, 96)` raio 18 `KC_CARD` (foco/borda `KC_ACCENT` quando sem resultados): ícone lupa à esquerda, texto `g_searchQuery` (scale 4, `KC_TXT`) ou placeholder `"Digite o nome de um filme ou série"` (scale 3, `KC_DIM`), chip à direita `X  Digitar` (ou `△  Digitar`).
- Abaixo (y=280):
  - `g_searchLoading`: spinner + `"Buscando em N addons..."` (scale 3, `KC_MUT`).
  - `g_searchErr[0]`: cartão central 1000x220 `KC_CARD` com a mensagem (scale 3, `KC_TXT`), quebra em 2 linhas se precisar, e dica (query vazia → `X Digitar`; senão `△ Digitar de novo   □ Limpar`).
  - `g_nsearch > 0`: `kc_grid_draw(g, g_searchResults, g_nsearch, g_searchCol, g_searchRow, g_searchScrollRow, nowUs)`.
- Dicas (`KC_HINTS_Y`): sem resultados: X Digitar, □ Limpar, L1/R1 Abas; com resultados: X Abrir, △ Buscar, O Voltar, L1/R1 Abas.

- [ ] **Step 5: Commit e verificar no CI**

```bash
git add app/src/ui_kaoscine.c
git commit -m "feat: KaosCine search tab with on-screen keyboard"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 14: Aba Addons (listar, adicionar via URL, ativar/desativar, remover)

**Files:**
- Modify: `app/src/kc_addons.h`, `app/src/kc_addons.c` (`kc_addon_find`)
- Modify: `app/src/ui_kaoscine.c` (aba `KC_TAB_ADDONS`)

**Interfaces:**
- Consumes: `kc_addons.h` (`kc_addon_count`, `kc_addon_at`, `kc_addon_online`, `kc_addon_add`, `kc_addon_remove`, `kc_addon_toggle`, `kc_addon_find`, `KC_REQ_MANIFEST`), `ime.h` (`ime_open`, `ime_poll`), `kc_core.h` (`kc_url_host`), `ui.h`, `notify.h` não (usar `kc_toast` da Task 10).
- Produces: `int kc_addon_find(const char *url);` (índice ou -1, sob mutex; comparação exata de `url`); estado `g_addonSel` (0 = linha "Adicionar addon", 1..n = addons), `g_addonScroll`, `g_addonConfirm` (-1 = fechado), `g_addonAdding`, `g_addonPending` (-1), `g_addonErr[160]`.

- [ ] **Step 1: `kc_addon_find` em `kc_addons.c/.h`**

```c
int kc_addon_find(const char *url) {
    int found = -1;
    if (!url || !url[0]) return -1;
    lock_store();
    for (int i = 0; i < g_n; i++) if (strcmp(g_addons[i].url, url) == 0) { found = i; break; }
    unlock_store();
    return found;
}
```

- [ ] **Step 2: Estado e input da aba em `ui_kaoscine.c`**

- `kc_tab_enter(KC_TAB_ADDONS)`: `g_addonSel = 0; g_addonScroll = 0; g_addonConfirm = -1; g_addonErr[0] = 0;`.
- `kc_ui_input` (com `g_focus == 0` e `g_tab == KC_TAB_ADDONS`):
  1. `g_addonConfirm >= 0`: X → `kc_addon_remove(g_addonConfirm); g_addonConfirm = -1;` se `g_addonSel > kc_addon_count()` ajusta para `kc_addon_count()`; `kc_toast("Addon removido", nowUs)`; Circle → `g_addonConfirm = -1`; retorna.
  2. `g_addonAdding`: retorna (teclado consumido pelo shell; resultado via `ime_poll` no tick).
  3. Up/Down movem `g_addonSel` em `0..n` com wrap (`n = kc_addon_count()`); se `g_addonSel >= 1`, `g_addonScroll` mantém `(g_addonSel - 1)` visível em janela de 6 linhas (clamp `0..max(0, n - 6)`).
  4. X: `g_addonSel == 0` → `g_addonErr[0] = 0; g_addonAdding = 1; ime_open("URL do manifest", "", 400);`; senão `g_addonConfirm = g_addonSel - 1;`.
  5. Quadrado com `g_addonSel >= 1`: `int on = kc_addon_toggle(g_addonSel - 1); if (on >= 0) kc_toast(on ? "Addon ativado" : "Addon desativado", nowUs);`.
  6. Circle na raiz: regra do shell (volta ao seletor de modo).

- [ ] **Step 3: Resultado do teclado e do manifest (em `kc_ui_tick` e no dreno de respostas)**

Em `kc_ui_tick`, antes do bloco do teclado de busca (`g_searchKb`, Task 13) e sob `if (g_addonAdding)`:

```c
if (g_addonAdding) {
    char buf[KC_URL_MAX];
    int ir = ime_poll(buf, sizeof buf);
    if (ir == 1) {
        g_addonAdding = 0;
        int rc = kc_addon_add(buf);
        if (rc == 0) {
            g_addonPending = kc_addon_find(buf);
            g_addonErr[0] = 0;
            kc_toast("Adicionando addon...", nowUs);
        } else if (rc == -2) {
            snprintf(g_addonErr, sizeof g_addonErr, "Addon já adicionado ou limite de 16 addons atingido");
        } else {
            snprintf(g_addonErr, sizeof g_addonErr, "URL inválida. Use http(s)://host/caminho/manifest.json");
        }
    } else if (ir == -1) {
        g_addonAdding = 0;
    }
}
```

No dreno de `kc_poll_reply`: `KC_REQ_MANIFEST` (respostas de refresh do boot são ignoradas; `body` é NULL, só `free` se não NULL):
```c
if (r.kind == KC_REQ_MANIFEST && r.addonIdx == g_addonPending) {
    g_addonPending = -1;
    const kc_addon_t *a = kc_addon_at(r.addonIdx);
    if (r.ok) {
        char msg[128];
        snprintf(msg, sizeof msg, "Addon \"%s\" adicionado", a && a->name[0] ? a->name : "sem nome");
        kc_toast(msg, nowUs);
    } else {
        kc_toast("Falha ao carregar o manifest (URL ou rede)", nowUs);
    }
}
```

- [ ] **Step 4: Desenho da aba**

- Linha fixa "Adicionar addon" em `(356, 150, 1508, 84)` raio 16: `+` em círculo `KC_ACCENT`, texto "Adicionar addon" (scale 3, `KC_TXT`), à direita dica "X  Informar URL do manifest" (scale 2, `KC_MUT`); foco (`g_addonSel == 0`): `KC_CARD_HI` + borda `KC_ACCENT` 3 px; senão `KC_CARD`.
- `g_addonErr[0]`: linha em `(356, 246)` `KC_GOLD` scale 2 (clip).
- Lista de addons (y=296, x=356, w=1508, h=104, gap 10, 6 visíveis a partir de `g_addonScroll`; `g_addonSel >= 1` foca o índice `g_addonSel - 1`):
  - Nome: `a->name[0] ? a->name : "Addon sem nome"` (scale 3, `KC_TXT`; desativado → `KC_MUT`).
  - Versão: `a->version[0] ? "v" + version : "versão desconhecida"` (scale 2, `KC_DIM`).
  - Host: `kc_url_host(a->url, host, sizeof host)` (scale 2, `KC_MUT`) — **nunca** a URL completa.
  - Selos à direita: `"Offline"` `KC_GOLD` se `!kc_addon_online(i)`; `"Ativo"` `KC_GREEN` se `a->enabled`; `"Desativado"` `KC_DIM` se `!a->enabled`.
  - Foco: `KC_CARD_HI` + barra `KC_ACCENT` 6 px à esquerda + borda `KC_ACCENT` 3 px.
  - Barra de rolagem fina à direita quando `n > 6`.
- Lista vazia (`n == 0`): cartão 1000x200 em `(356, 300)` `KC_CARD`: "Nenhum addon instalado" (scale 4, `KC_TXT`) + "Pressione X em \"Adicionar addon\" e informe a URL do manifest.json" (scale 2, `KC_MUT`).
- Confirmação de remoção (`g_addonConfirm >= 0`): painel central 660x230 `KC_CARD` borda `KC_LINE`: "Remover addon?" (scale 4, `KC_TXT`), nome do addon (scale 3, `KC_MUT`, clip), `ui_hints` centralizado: `X Remover   O Cancelar`.
- Dicas (`KC_HINTS_Y`): X Adicionar/Remover, □ Ativar/Desativar, O Voltar. Teclado aberto é desenhado por cima (Task 13).

- [ ] **Step 5: Commit e verificar no CI**

```bash
git add app/src/kc_addons.c app/src/kc_addons.h app/src/ui_kaoscine.c
git commit -m "feat: KaosCine addons tab (add, toggle, remove)"
git push kaos main
```

Esperado: `pkg-linux` verde.

---

### Task 15: PKG privado com addon BestCine embutido

**Files:**
- Modify: `.gitignore` (adicionar `app/src/kc_private_addons.h`)
- Modify: `app/src/kc_addons.c` (seed privado no `kc_addons_init`)
- Modify: `build.sh` (nome da saída por `KC_PKG_NAME` ou detecção do header privado)
- Modify: `.github/workflows/build.yml` (upload `dist/*.pkg` nos dois jobs)
- Create (local, **nunca no repo público**): `app/src/kc_private_addons.h`
- Create (remoto privado): repositório `DriNGK-777/KaosCine-PS4-private`, branch `private` = `main` + commit do header privado.

**Interfaces:**
- Consumes: `kc_addon_find` (Task 14), `kc_addons_init`/`save_addons` (Task 5), `kc_manifest_base` (Task 3).
- Produces: quando `app/src/kc_private_addons.h` existe no checkout, o `eboot.bin` embute `KC_PRIVATE_ADDONS[]` e `kc_addons_init` semeia `addons.json` com esses addons; `build.sh` gera `dist/KaosCine_PS4_13.52_private.pkg`. No repo público (sem o header) nada muda: `dist/KaosCine_PS4_13.52.pkg`.

- [ ] **Step 1: `.gitignore`**

Acrescentar ao final:

```gitignore
# private build addon seed (only tracked in the private mirror repo)
app/src/kc_private_addons.h
```

- [ ] **Step 2: Seed no `kc_addons.c`**

No topo de `kc_addons.c`, após os includes:

```c
/* Private builds drop kc_private_addons.h into app/src/ (gitignored here).
 * Format: #define KC_PRIVATE_ADDONS { "https://.../manifest.json", NULL } */
#if defined(__has_include)
#  if __has_include("kc_private_addons.h")
#    include "kc_private_addons.h"
#  endif
#endif
#ifndef KC_PRIVATE_ADDONS
#define KC_PRIVATE_ADDONS { NULL }
#endif
```

Em `kc_addons_init`, depois de carregar `addons.json`/caches de manifest e antes de iniciar o refresh/worker:

```c
{
    static const char *const priv[] = KC_PRIVATE_ADDONS;
    int changed = 0;
    for (int k = 0; priv[k]; k++) {
        char base[KC_URL_MAX];
        if (kc_manifest_base(priv[k], base, sizeof base) != 0) continue;
        if (kc_addon_find(priv[k]) >= 0) continue;   /* nunca sobrescreve enabled/remoção do usuário */
        if (g_n >= KC_MAX_ADDONS) break;
        kc_addon_t *a = &g_addons[g_n++];
        memset(a, 0, sizeof *a);
        snprintf(a->url, sizeof a->url, "%s", priv[k]);
        snprintf(a->base, sizeof a->base, "%s", base);
        a->enabled = 1;
        changed = 1;
    }
    if (changed) save_addons();
}
```

Rodar o seed depois de criar o mutex do store (Task 5) e antes de enfileirar o refresh. O seed não imprime nada (sem log da URL). O addon privado pode ser desativado na aba Addons; se removido, volta no próximo boot (documentar no README/checklist).

- [ ] **Step 3: `build.sh` — nome da saída**

Trocar as linhas 60-61 por:

```bash
OUT="${KC_PKG_NAME:-KaosCine_PS4_13.52.pkg}"
if [ -z "${KC_PKG_NAME:-}" ] && [ -f "$HERE/app/src/kc_private_addons.h" ]; then
    OUT="KaosCine_PS4_13.52_private.pkg"
fi
```

(`build.sh` já copia `$PKG` para `$HERE/dist/$OUT`.)

- [ ] **Step 4: Workflow — artefato `dist/*.pkg`**

Nos jobs `pkg-linux` e `pkg`, trocar `path: dist/KaosCine_PS4_13.52.pkg` por `path: dist/*.pkg` (mantendo `if-no-files-found: error`; nomes dos artefatos `KaosCine-pkg` e `KaosCine-pkg-macos`). Assim o repo público gera só o `.pkg` público e o privado gera só o privado, com o mesmo workflow.

- [ ] **Step 5: Commit público, push e verificação de vazamento**

```bash
git add .gitignore app/src/kc_addons.c build.sh .github/workflows/build.yml
git commit -m "build: private addon seed hook and private pkg output name"
git push kaos main
```

Verificar: CI público verde; `git ls-files app/src/kc_private_addons.h` vazio; `git log --all --format=%H -- app/src/kc_private_addons.h` vazio no `main`; busca pelo domínio do addon privado nos arquivos rastreados/histórico público (`git grep -n "bestcine.dpdns.org/" $(git rev-list --all)`) vazia. Baixar o artefato público e confirmar que contém `KaosCine_PS4_13.52.pkg` (não o privado).

- [ ] **Step 6: Criar o repositório privado e a branch `private`**

```bash
gh repo create DriNGK-777/KaosCine-PS4-private --private --description "KaosCine private build (embedded private addon)"
git remote add priv https://github.com/DriNGK-777/KaosCine-PS4-private.git
git checkout -b private
```

Criar `app/src/kc_private_addons.h` localmente com a URL do manifest privado fornecida pelo dono (sem imprimir a URL no terminal, no commit ou em logs), no formato:

```c
/* Private build only. Never commit to the public repository. */
#define KC_PRIVATE_ADDONS { "<URL do manifest privado>", NULL }
```

```bash
git add -f app/src/kc_private_addons.h
git commit -m "chore: embed private addon seed (private build only)"
git push -u priv private:main
git checkout main
```

Conferir: `gh repo view DriNGK-777/KaosCine-PS4-private --json isPrivate` → `true`; o commit do header existe só na branch `private` local e no `priv/main`, nunca em `kaos/main`.

- [ ] **Step 7: CI privado e download do PKG privado**

```bash
gh run list -R DriNGK-777/KaosCine-PS4-private -L 3
gh run watch -R DriNGK-777/KaosCine-PS4-private <run-id>
gh run download -R DriNGK-777/KaosCine-PS4-private <run-id> -n KaosCine-pkg -D "$TEMP/kc-private"
```

Em PowerShell: `gh run download ... -D "$env:TEMP\kc-private"`. Esperado: `KaosCine_PS4_13.52_private.pkg` (tamanho próximo ao público). Não anexar esse arquivo a release pública nem copiá-lo para pasta sincronizada.

- [ ] **Step 8: Rotina de sincronização (documentar no README, Task 16)**

```bash
git checkout private && git merge main --no-edit && git push priv private:main && git checkout main
```

Cada tarefa futura: commit/push em `kaos main`; depois sincroniza `private` e o CI privado gera novo `KaosCine_PS4_13.52_private.pkg`.

---

### Task 16: Documentação, checklist de teste e verificação final

**Files:**
- Modify: `README.md`
- Create: `docs/kaoscine-ps4-teste.md`
- Commit: `docs/`

**Interfaces:**
- Consumes: tudo das Tasks 1-15.
- Produces: README do fork, checklist de hardware, confirmação final de CI/artefatos/vazamento.

- [ ] **Step 1: README.md**

Reescrever o topo do README mantendo créditos e licença herdada:

- O que é o KaosCine (app homebrew PS4 13.52/GoldHEN, seletor de modos KaosCine + PS4 Cast).
- Instalação no 13.52: GoldHEN 2.4b18.11+, Package Installer, `dist/KaosCine_PS4_13.52.pkg` (artefato do CI Linux).
- Controles completos (seletor, cinema ocioso, player cinema, PS4 Cast) conforme seção 8 do design.
- Addons: aba Addons, formato de URL (`.../manifest.json`), armazenamento em `/data/kaoscine/addons.json`, cache em `/data/kaoscine/manifests/` e `/data/kaoscine/cache/`, só links diretos http/https (sem torrent/P2P).
- TV ao Vivo: reusa canais/EPG/logos do PS4 Cast (dados em `/data/ps4cast_*`).
- Build: CI (workflows Linux/macOS), build local Linux/macOS (`./portlibs/fetch.sh`, `./portlibs/build-bearssl.sh`, `./portlibs/build-ffmpeg-616.sh`, `./scripts/fetch-toolchain.sh`, `./build.sh WERROR=1`), `make -C tests/host test`.
- **Build privado**: explica que existe um repo privado `DriNGK-777/KaosCine-PS4-private` cuja branch `private` adiciona `app/src/kc_private_addons.h` (gitignored aqui) com o addon privado pré-instalado; o build privado gera `dist/KaosCine_PS4_13.52_private.pkg`; mesmo `TITLE_ID` (instalar por cima do público, preservando `/data/kaoscine`); rotina de sincronização (Task 15 Step 8); aviso para nunca commitar a URL do addon privado nem anexar o `.pkg` privado a release pública.
- Limitações: codecs (matriz do FFmpeg do PS4 Cast), TLS, catálogos `tv` de addons ignorados na v1, emoji em nomes de catálogo viram `?`, busca só funciona com addons que declaram catálogo com extra `search`, sem paginação.
- Aviso legal: o app não fornece conteúdo; addons e links são responsabilidade do usuário.
- Créditos: `darkwitchblade/ps4-cast`, cJSON (MIT, `app/src/cJSON.LICENSE`), FFmpeg, BearSSL, stb_image, OpenOrbis; licença do fork herdada.

- [ ] **Step 2: `docs/kaoscine-ps4-teste.md`**

Checklist numerado para o dono testar no PS4 13.52 (marcar `[ ]`):

1. Instalar `KaosCine_PS4_13.52.pkg` via Package Installer do GoldHEN; abrir o app.
2. Boot cai no seletor com dois cartões; D-Pad/analógico alterna; X no KaosCine entra; Options abre "Sair do aplicativo?" (Círculo cancela); no seletor X em PS4 Cast abre o lobby.
3. Cinema: sidebar com Filmes/Séries/TV ao Vivo/Buscar/Addons; L1/R1 trocam abas; Círculo na raiz volta ao seletor; item "PS4 Cast" na sidebar troca de modo.
4. Addons: X em "Adicionar addon", digitar URL de manifest (teclado na tela: D-Pad/analógico, X, Círculo, Quadrado apaga), manifest válido aparece com nome/versão/host (nunca URL completa); Quadrado ativa/desativa; X remove com confirmação; URL inválida mostra erro e não trava.
5. Filmes/Séries: catálogo carrega, pôsteres aparecem (primeiro placeholder, depois capa), Quadrado/L2/R2 troca catálogo, navegação/rolagem, X abre detalhes.
6. Detalhes de filme: pôster, sinopse, ano/gêneros/nota; X abre streams. Detalhes de série: temporadas (◀▶/L1/R1), episódios, X abre streams com `T1E2`.
7. Streams: lista com addon, título, selo "Direto", host; X toca; links torrent/P2P não aparecem; addon offline mostra erro claro.
8. Player cinema: HUD inferior com título, tempo e barra; X pausa/continua; Círculo para e volta aos streams; ◀▶ ±15 s; L1/R1 ±60 s; Quadrado reinicia; Options abre menu; Triângulo não sai do app; testar HLS `.m3u8` e MP4 direto; stream inválido mostra cartão "Não foi possível reproduzir" com Tentar de novo/Fechar.
9. TV ao Vivo: lista/bouquets, canais grátis (Quadrado), logos, EPG (agora/depois), favorito (Quadrado), X assiste, L1/R1 canal, L2/R2 bouquet, Down guia.
10. Buscar: com addon sem busca (ex.: addon privado) mostra "Nenhum addon ativo tem catálogo de busca"; com addon que tem busca, digitar e ver resultados, X abre detalhes.
11. PS4 Cast: lobby com QR/URL, cast do celular toca; Options ocioso abre menu "Voltar ao seletor / Sair"; Triângulo sai limpo; Square abre pareamento (2 min).
12. **PKG privado** (`KaosCine_PS4_13.52_private.pkg`): instalar por cima; abrir Addons e conferir "BestCine" já listado, ativo, host `bestcine.dpdns.org`; Filmes/Séries mostram os catálogos BestCine; abrir um título, listar streams e tocar um link direto; remover BestCine e reiniciar o app → volta semeado; desativar e reiniciar → continua desativado.
13. Saída limpa: Options → Sair do aplicativo não mostra diálogo de crash do sistema.
14. Observações: registrar codecs/streams que falharam (limitação conhecida), comportamento em Wi-Fi fraca e tempo de abertura do primeiro stream.

- [ ] **Step 3: Verificação final**

```bash
git add README.md docs/kaoscine-ps4-teste.md
git commit -m "docs: KaosCine README and PS4 test checklist"
git push kaos main
git checkout private && git merge main --no-edit && git push priv private:main && git checkout main
gh run list -R DriNGK-777/KaosCine-PS4 -L 2
gh run list -R DriNGK-777/KaosCine-PS4-private -L 2
```

Conferir:
- `pkg-linux` e `pkg` (macOS) verdes no público; `pkg-linux` e `pkg` verdes no privado.
- Artefato público contém `KaosCine_PS4_13.52.pkg`; artefato privado contém `KaosCine_PS4_13.52_private.pkg`.
- Repo público sem `kc_private_addons.h` rastreado e sem a URL privada no histórico (`git grep -n "bestcine.dpdns.org/" $(git rev-list --all)` vazio).
- `gh repo view DriNGK-777/KaosCine-PS4-private --json isPrivate` → `true`.
- Testes host (`make -C tests/host test`) verdes no log do CI.

- [ ] **Step 4: Resposta final ao dono**

Informar: links/artefatos dos dois PKGs (público e privado), o que foi testado no CI, o que depende de teste no console (checklist), e lembrete de manter o repo privado e o `.pkg` privado fora de lugares públicos.




