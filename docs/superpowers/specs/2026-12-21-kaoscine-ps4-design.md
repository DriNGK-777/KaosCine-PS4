# KaosCine PS4 — Design

Data: 2026-12-21
Status: aprovado pelo dono (design e mockups)

## 1. Intenção e por quê

Criar o **KaosCine** como aplicativo homebrew nativo de PS4 (C, OpenOrbis, fake-signed `.pkg`),
100% autônomo no console: interface 1080p controlada só pelo DualShock 4, gerenciamento de
addons no protocolo Stremio, catálogos de filmes/séries/TV ao vivo, busca e player de links
diretos. Nada de PC ou celular controlando o app.

O dono também quer manter o **PS4 Cast** (receptor de cast/DLNA) funcionando, porém
**separado visualmente** do KaosCine: dois "espaços" distintos dentro do mesmo `.pkg`, cada um
com identidade própria e bonito por si só.

Base escolhida: fork de `darkwitchblade/ps4-cast` (engine de player, render 1080p, TLS, HLS,
Videodec2 já testada em PS4 real), com a camada KaosCine nova por cima.

## 2. Objetivos

- Um `.pkg` chamado `KaosCine_PS4_13.52.pkg`, instalável via Package Installer do GoldHEN
  em PS4 13.52 (GoldHEN 2.4b18.11+), com `eboot.bin` fself, `param.sfo` e ícone KaosCine.
- Tela inicial de seleção de modo com dois cartões: **KaosCine** (cinema) e **PS4 Cast** (receptor).
  Os dois modos são telas radicalmente separadas, cada uma com tema próprio.
- Modo KaosCine:
  - Sidebar com abas: Filmes, Séries, TV ao Vivo, Buscar, Addons; rodapé com atalho "PS4 Cast".
  - Grade de pôsteres com capas baixadas e cacheadas em disco, sem travar a UI.
  - Detalhes do título (sinopse, ano, gênero, pôster) e lista de streams diretos.
  - Player de links diretos http/https (MP4, MKV, HLS `.m3u8`, Debrid, IPTV), ignorando
    `magnet:` e torrent. HUD inferior discreta com título, tempo atual/total e buffering.
  - Aba Addons: listar, adicionar via URL de manifest, ativar/desativar, remover.
  - Aba Buscar: consulta addons com catálogo de busca (extra `search`) e abre resultado.
  - TV ao Vivo: reutiliza armazenamento de canais, EPG, logos e canais grátis do PS4 Cast,
    com visual KaosCine.
- Modo PS4 Cast: lobby atual (QR, URL, pareamento, DLNA/UPnP, receptor de cast, HUD e menu de
  opções existentes) preservado como está, com uma porta de volta para o seletor de modo.
- Controles DualShock 4 completos nos dois modos, incluindo analógico esquerdo na navegação
  do KaosCine, L1/R1 para trocar abas, X selecionar/play-pause, Círculo voltar, Triângulo
  teclado, setas esquerda/direita ±15 s no player.
- Build reproduzível em GitHub Actions (Ubuntu, OpenOrbis v0.5.4) gerando o `.pkg` como artefato,
  mais o build macOS existente mantido como reserva.

## 3. Não-objetivos

- Não portar o código Kotlin/Compose do KaosCine/BestCine (não roda em PS4; só a identidade e
  conceitos de tela foram aproveitados).
- Não usar SDL2, OpenGL ES, ImGui, libcurl ou mbedTLS (o PS4 Cast já resolve render com
  `libSceVideoOut` e HTTPS com BearSSL + fallback SceHttp; ver seção 5).
- Não usar `sceAvPlayer` (a engine FFmpeg 6.1.6 + `sceVideodec2` do PS4 Cast é a que está testada).
- Não suportar torrent/P2P, contas Stremio, sincronização, legendas externas novas, downloads.
- Não copiar código do `stremio-ps4` (licença PolyForm Noncommercial).
- Não prometer teste em hardware real nesta máquina: o primeiro `.pkg` é compilado e empacotado
  em CI; o teste no console 13.52 é feito pelo dono com checklist entregue.

## 4. Abordagens consideradas

1. **Fork do PS4 Cast + camada KaosCine (escolhida).** Mantém engine, testes e build; adiciona
   módulos novos e as telas de cinema. Custo: pkg maior e convivência com código legado.
2. Repositório limpo copiando só a engine. Binário menor, porém cirurgia arriscada: `main.c`
   e `httpd.c` concentram estado de canais/config que o player e o cast usam.
3. App novo do zero. Descartada: perde player já testado em PS4 e a licença do projeto
   público equivalente proíbe cópia.

## 5. Decisões já tomadas (com motivo)

| Tema | Decisão | Motivo |
|---|---|---|
| Render | `gfx.c` + `ui.c` (framebuffer 1920x1080 via `libSceVideoOut`, fonte embutida) | já funciona em PS4 real; zero dependência nova |
| Imagens | `stb_image.h` já incluso + `gfx_image`; miniaturas ~300x450 ARGB na memória | mesmo padrão de `logo.c` (worker + cache) |
| HTTPS | `aseg_fetch_opts` (BearSSL; fallback `native_http`/SceHttp) | já lida com redirects, keep-alive e timeout |
| Certificados | Fetches de addon/metadados chamam `tls_set_verify(0)` (equivalente ao `CURLOPT_SSL_VERIFYPEER=0` pedido) e restauram depois | PC do PS4 tem raiz antiga; pedido explícito do dono |
| Player | `player_play_async(spec)` existente (FFmpeg demux/áudio + `sceVideodec2` HW H.264 + fallback) | provado em PS4; HLS, AAC/AC3, seek, reconexão |
| JSON | `cJSON` vendorizado (`src/cJSON.c`, `src/cJSON.h`, MIT) | simples, domínio público de uso, host-testável |
| Teclado | Teclado na tela do KaosCine (mockup `06-cinema-buscar-teclado.png`) como caminho principal; `libSceImeDialog` opcional atrás de `IME_NATIVE=1` | o header `ImeDialog.h` do OpenOrbis v0.5.4 não devolve o texto no resultado (`OrbisDialogResult` só tem `endstatus`); o teclado na tela segue o tema, funciona sem stub e cobre o pedido de digitar URL/busca com o controle |
| Build | GitHub Actions `ubuntu-24.04` + OpenOrbis v0.5.4 tarball + BearSSL + FFmpeg dos scripts atuais (ajustados para Linux); job macOS existente fica | máquina local não tem WSL/Docker/make; Linux é mais barato/rápido que macOS |
| Repositório | Fork `darkwitchblade/ps4-cast` → `DriNGK-777/KaosCine-PS4` | mantém histórico e créditos; dono tem `gh` autenticado |
| Pkg | `TITLE_ID=KCPS00001`, `CONTENT_ID=IV0000-KCPS00001_00-KAOSCINE00000001`, `SYSTEM_VER=0x05050000`, `TITLE=KaosCine`, `VERSION=01.00`, saída `dist/KaosCine_PS4_13.52.pkg` | compatibilidade máxima com GoldHEN 13.52; nome pedido |
| Dados | Tudo do KaosCine em `/data/kaoscine/` (ver seção 7); dados do PS4 Cast continuam em `/data/ps4cast_*` | isolamento entre modos |
| Addon privado | Embutido só no PKG privado via `app/src/kc_private_addons.h` (gitignored no repo público) + seed no `kc_addons_init`; UI, logs e commits mostram só o host | a URL do manifest privado contém token secreto; repo e CI públicos não podem conter nem gerar artefato com ela |
| Pkg privado | Mesmo build + `kc_private_addons.h`, gerado no repo privado `DriNGK-777/KaosCine-PS4-private`, saída `dist/KaosCine_PS4_13.52_private.pkg`; mesmo `TITLE_ID` do público | artefato de CI de repo público é baixável por qualquer um; mesmo `TITLE_ID` instala por cima do público preservando `/data/kaoscine` |

## 6. Arquitetura

### 6.1 Modos e fluxo de telas

```
Boot → MODE_CHOOSE (seletor de modo)
        ├─ cartão KaosCine  → MODE_CINEMA
        └─ cartão PS4 Cast → MODE_CAST

MODE_CINEMA
  sidebar: Filmes | Séries | TV ao Vivo | Buscar | Addons   (rodapé: PS4 Cast)
  Filmes/Séries: grade de pôsteres (catálogo selecionável com L2/R2 ou Square)
        └─ X → DETALHES → X (Assistir) → LISTA DE STREAMS → X → PLAYER
  TV ao Vivo: lista de canais/bouquets (reusa store/EPG/logos/free-TV)
        └─ X → PLAYER (origem IPTV, zapping L1/R1, Down guia)
  Buscar: texto do teclado → grade de resultados de todos os addons
  Addons: lista + "Adicionar addon" (X) → teclado de URL → valida manifest → salva
  Players: HUD cinema próprio; Círculo para e volta (streams/detalhes)

MODE_CAST
  lobby atual do PS4 Cast (QR/URL/pairing/DLNA) + cast remoto
        └─ Options (ocioso) → "Ir para KaosCine / Seletor de modos"
```

- `AppMode` (`MODE_CHOOSE`, `MODE_CINEMA`, `MODE_CAST`) é estado novo em `main.c`.
- O boot SEMPRE cai em `MODE_CHOOSE` (custo de um botão; os dois modos ficam visíveis).
- No seletor: D-Pad/analógico esquerda/direita escolhe cartão, X entra, Options abre diálogo
  "Sair do aplicativo" (X confirma, Círculo cancela) usando o teardown atual
  (`player_shutdown`, `LoadExec("exit")`).
- Em `MODE_CINEMA`: Círculo na raiz (sem detalhe/lista/teclado aberto) volta ao seletor.
  O item "PS4 Cast" na sidebar também troca de modo.
- Em `MODE_CAST`: o lobby ganha a dica "Options  trocar de modo"; Options ocioso abre um menu
  pequeno com "Voltar ao seletor" e "Sair". Triangle no Cast continua saindo do app (como hoje).
- O receptor de cast (HTTP server, DLNA, push remoto) continua rodando em qualquer modo, então
  um cast enviado pelo celular acorda o player mesmo dentro do KaosCine (origem CAST, volta
  para o HUD de cast). O "L1/R1 Cast/Live TV" do lobby legado some: TV ao Vivo agora vive no
  KaosCine. `HomeMode`/`/data/ps4cast_home_mode` deixam de ser usados pela UI.

### 6.2 Módulos novos (todos em `app/src/`, nomes finais a critério do construtor)

Módulos novos em `app/src/`: `kc_model.h` (structs), `kc_core.c/.h` e `kc_json.c/.h` (lógica pura,
testável no host), `kc_addons.c/.h` (store em `/data/kaoscine` + worker de rede), `posters.c/.h`,
`ime.c/.h`, `ui_kaoscine.c/.h` (telas do cinema + seletor de modo), mais os vendorizados
`cJSON.c/.h` (MIT). A lógica pura fica separada da camada Orbis para os testes host.

- **`kc_addons.c/.h` + `kc_core.c/.h` + `kc_json.c/.h` — cliente de addons.**
  - Lista persistida `kc_addon_t { char url[512]; char base[512]; char name[96]; char version[32];
    int enabled; }` (até 16 addons). `name`/`version`/`base` são cache do último manifest válido.
  - `addons_load()/addons_save()` em `/data/kaoscine/addons.json` (cria diretório com
    `sceKernelMkdir` se faltar). No boot, a UI mostra os addons do cache imediatamente e um
    refresh de manifest roda em segundo plano; offline, o addon aparece com o nome em cache e
    selo "Offline", nunca some.
  - Seed privado (só no build privado): se `app/src/kc_private_addons.h` existir (gitignored
    no repo público; incluído com `__has_include`), `kc_addons_init` garante que cada URL de
    `KC_PRIVATE_ADDONS[]` exista em `addons.json` — adiciona se ausente com `enabled=1`, sem
    sobrescrever um addon existente, e salva. O addon privado pode ser desativado; se
    removido, volta no próximo boot. Nenhuma URL completa vai para UI, toasts ou logs: a aba
    Addons mostra só o host (`kc_url_host`).
  - `addons_fetch_manifest(url)` → valida JSON no formato do protocolo Stremio: `id`, `name`,
    `version`, `resources` (aceita tanto strings quanto objetos `{name, types, idPrefixes}`),
    `types`, `catalogs[]` (`{type, id, name, extra[]}`) e `idPrefixes`. Base = URL sem
    `/manifest.json`. `idPrefixes`, quando existir no recurso, filtra para quais itens o addon
    é consultado em `meta`/`stream`.
  - Catálogo: `GET {base}/catalog/{type}/{id}.json` (sem extra) ou
    `{base}/catalog/{type}/{id}/{extra}.json` com extra URL-encoded montado a partir das chaves
    declaradas em `catalogs[].extra` + valores disponíveis (`search=termo`, `genre=...`,
    `skip=N`). Resposta: `{ "metas": [ { id, type, name, poster, posterShape, background,
    description, releaseInfo, genres, imdbRating, runtime } ] }`. v1 mostra só a primeira
    resposta (sem paginação/"carregar mais").
  - Metadados: `GET {base}/meta/{type}/{id}.json` para o addon que declarar o recurso `meta`;
    se falhar ou não existir, usa os campos do item de catálogo. Para séries, `meta.videos[]`
    (`id`, `season`, `episode`, `title`, `thumbnail`) alimenta o seletor de temporada/episódio.
  - Streams: `GET {base}/stream/{type}/{id}.json` em todos os addons habilitados que suportam o
    tipo/id. Para séries, o id enviado é `{id}:{temporada}:{episódio}` (ex.: `tt123:1:2`);
    filmes usam o id do catálogo. Se a série não tiver `videos[]`, a tela de detalhes oferece
    "Buscar streams" com o id puro. Aceita só itens com `url` começando em `http://` ou
    `https://`; ignora `infoHash`, `magnet:` e `externalUrl`. Guarda `name`/`title`/`description`
    do addon para exibição. `behaviorHints.proxyHeaders` é ignorado (só links diretos).
  - Junção base+path, montagem de extra, id de episódio e filtro de URL direta ficam em funções
    puras, testáveis no host.
  - Todas as requisições rodam em **uma worker thread** própria (padrão `logo.c`/`openq.c`:
    pedido mais novo vence, resposta entregue por polling na thread principal). Canal
    `ASEG_CH_BG` ou `ASEG_CH_UI` (nunca os de vídeo). `tls_set_verify(0)` durante o fetch;
    restaura o valor anterior. Limites: 2 MB por JSON, timeout 20 s, até 4 tentativas de redirect
    (já feito pelo `aseg`).
- **`posters.c/.h` — cache de pôsteres.**
  - Cache em disco: `/data/kaoscine/cache/<fnv64(url)>.img` (bytes originais baixados; máx 4 MB;
    até ~400 arquivos; se passar, apaga os mais antigos por mtime).
  - Memória: slots LRU (~48 imagens decodificadas 300x450 ARGB; `poster_tick()` na thread
    principal adota/descarta, como `logo_tick`).
  - Worker próprio com `ASEG_CH_IMG`; `stb_image` decodifica e reduz; gera ARGB.
  - API: `poster_request(url)` (chamado ao desenhar), `poster_draw(g,x,y,w,h,url)` devolve 1 se
    desenhou; senão UI desenha placeholder (cartão cinza com inicial).
- **`ime.c/.h` — entrada de texto.**
  - `ime_open(title, initial, maxLen)` / `ime_poll(char *out)` (não bloqueante no loop de UI).
  - Estratégia A: `libSceImeDialog` (`sceImeDialogInit/GetStatus/GetResult/Terminate`) com
    `ORBIS_IME_DIALOG_MAX_TEXTLENGTH`; inclui tentativa de texto inicial e tipo de teclado
    URL quando disponível no header.
  - Estratégia B (fallback compilado por `#ifdef`/flag, ou em runtime se o init falhar): teclado
    na tela 1920x1080 do KaosCine: 4 linhas (abc, maiúsculas, símbolos de URL `:/.-_?=&%#+`,
    espaço/backspace/concluir/cancelar), cursor navegável por D-Pad/analógico, X seleciona,
    Círculo cancela, segurar backspace apaga continuamente.
- **`ui_kaoscine.c/.h` — telas do modo cinema.**
  - Estado: `KcTab`, seleção por aba, grade (col,row,scroll), detalhe aberto, lista de streams,
    status de carregamento/erro, foco da sidebar, toasts.
  - Tema: `KC_BG={0x0B,0x0B,0x0E}`, `KC_CARD={0x16,0x16,0x1D}`, `KC_ACCENT={0xE5,0x09,0x14}`,
    `KC_TXT={0xF2,0xF2,0xF5}`, `KC_MUT={0x8A,0x8A,0x96}`, `KC_LINE={0x26,0x26,0x30}`.
  - Tema Cast (modo PS4 Cast) continua o azul atual (`#5B8CFF` etc.), intocado.
  - Desenho só com `gfx_*`/`ui_*`; pôster via `poster_draw`; ícones simples desenhados por
    primitivas (filme, série, TV, lupa, puzzle/addon, cast).
  - Layout (1920x1080):
    - Sidebar 300 px: wordmark "KAOSCINE" (letras maiores, "KAOS" branco + "CINE" vermelho),
      abas com ícone + rótulo (aba ativa: pílula vermelha/cartão `#16161D` com barra vermelha à
      esquerda), rodapé com hora e item "PS4 Cast".
    - Cabeçalho do conteúdo: nome do catálogo, contador de itens, seletor de catálogo com
      `< >` (L2/R2 ou Square quando houver mais de um catálogo do mesmo tipo).
    - Grade: 5 colunas x 2 linhas visíveis, pôster 232x348 (cantos 14 px) + título em até 2
      linhas abaixo; foco = anel vermelho 4 px + leve ampliação, rolagem que mantém o foco
      visível. Mockups de referência em `docs/superpowers/specs/mockups/` (HTML + PNGs 1920x1080
      de todas as telas: seletor de modo, grade, detalhe de série, streams, addons, busca com
      teclado, HUD do player, buffering, TV ao Vivo e lobby do PS4 Cast). O visual implementado
      deve seguir esses mockups, adaptado ao que o `gfx.c` desenha (sem sombras/blur reais).
    - Detalhe (filme): pôster grande à esquerda, título, ano/nota/gêneros, sinopse em bloco,
      rodapé de dicas ("X  Assistir / streams", "Círculo  Voltar").
    - Detalhe (série): mesmos dados + seletor de temporada (L1/R1 ou Esq/Dir) e lista de
      episódios (título, `T1E2`, miniatura se houver); X num episódio abre a lista de streams
      com o id `{id}:{temporada}:{episódio}`. Sem `videos[]`, mostra "Buscar streams" com id puro.
    - Streams: cartões em lista (addon de origem, nome, "Direto" em verde, URL encurtada);
      X inicia; carregando = spinner + "Buscando streams em N addons".
    - Addons: cartões com nome, versão, domínio, estado (Ativo/Desativado), linha
      "+ Adicionar addon (X)" no topo; dicas "X  Adicionar/Remover   Quadrado  Ativar/Desativar".
    - Vazio/erro: cartão central com mensagem e próxima ação (ex.: "Nenhum addon ativo —
      abra Addons e adicione um manifest.json").
  - Ordem de desenho e overlays seguem o padrão do `main.c`: pôsteres/imagens só referenciados
    por `gfx_image` e liberados apenas em `poster_tick`.

### 6.3 Integração em `main.c`

- Novos estados: `AppMode`, `PLAYBACK_CINEMA` (amplia `PlaybackOrigin`).
- Ordem do loop: `pad_poll` → `pad_held` (e leitura de analógico para o KaosCine) → se
  `MODE_CINEMA` e não player: `ui_kaoscine_input(pressed, ...)` e `ui_kaoscine_draw(&g)`; se
  `MODE_CHOOSE`: `mode_choose_input/draw`; se `MODE_CAST` ocioso: lobby atual.
- Cinema chama `player_play_async(spec)` com a URL direta (sem opções extras, ou
  `|Referer=` se `behaviorHints` do addon trouxer — opcional, só se simples). Reaproveita
  `player_poll_open`, `player_buffering`, `player_progress`, `player_pause`, `player_seek`,
  reconexão de live e watchdog sem mudança.
- Player em `PLAYBACK_CINEMA`:
  - X: pause/continua. Círculo: para e volta à lista de streams. Setas Esq/Dir: `player_seek_relative(-15/+15)`.
    L1/R1: ±60 s. Quadrado: reinicia (ou nada em live). Options: menu atual de opções/stats.
    Triângulo: nada (ou mostra HUD).
  - HUD cinema (desenhado quando `hudUntil` ativo ou pausado/buffering): barra inferior em
    gradiente escuro (~140 px), título (nome do título + episódio, se houver), tempo
    `atual / total` (ou "AO VIVO"), barra de progresso vermelha com alça; pílula central
    "Bufferizando NN%" quando `player_buffering()`. Qualquer botão reacende o HUD por 5 s.
  - `player_request_bar_clear()` após desenhar overlay, igual ao cast.
- `PLAYBACK_IPTV` dentro do cinema mantém controles atuais (L1/R1 canal, L2/R2 bouquet, Down guia).
- `PLAYBACK_CAST` mantém scrub atual (L1/R1/R2 etc.), inalterado.
- `setvbuf`, watchdog, user logado, fail-closed de ANONYMOUS, `sceSystemServicePowerTick` e
  teardown continuam valendo para tudo.

### 6.4 Mudanças em `httpd`/canais

- Nenhuma mudança de protocolo. A UI de TV ao Vivo do cinema lê o mesmo store
  (`httpd_chan_*`, `httpd_chan_rail_*`, `epg_*`, `logo_*`, `httpd_freetv_start`) e chama
  `player_play_async` com origem IPTV.
- Canais grátis (Square) e atualização de playlist continuam disponíveis na aba TV ao Vivo.
- Dados em `/data/ps4cast_channels.txt`, `/data/ps4cast_favs.txt`, etc. permanecem os mesmos
  (canais, EPG e progresso já existentes sobrevivem à atualização).

### 6.5 Pôster/layout constants

- Constantes de layout em um só lugar (`ui_kaoscine.c` topo). O preview host existente
  (`tools/uipreview.c`) continua compilando para as telas do PS4 Cast; um modo "kaoscine" no
  preview fica opcional/pós-v1 (os PNGs de referência já estão em `docs/superpowers/specs/mockups/`).

## 7. Dados em disco

```
/data/kaoscine/
  addons.json          {"addons":[{"url":"https://host/manifest.json","base":"https://host","name":"Addon","version":"1.0.0","enabled":true}]}
  manifests/<fnv64>.json  último manifest válido de cada URL (roteamento offline de catálogo/meta/stream)
  state.json           reservado (aba/catálogo preferidos; opcional)
  cache/<fnv64>.img    bytes originais de pôster baixados (limite 4 MB por arquivo, ~400 arquivos)
```

`url`, `enabled` são o estado; `base`, `name`, `version` são cache do manifest e podem faltar
(arquivo antigo ou addon nunca validado) — o loader aceita os dois formatos.

No build privado, `app/src/kc_private_addons.h` (fora do repo público) define
`KC_PRIVATE_ADDONS[]` com a URL do manifest privado. O header é embutido no `eboot.bin`; a URL
nunca aparece em `addons.json` de exemplo, README, logs ou UI (a UI mostra só o host).

- `addons.json`: escrita atômica (grava `.tmp`, renomeia com `sceKernelRename`; se falhar, grava
  direto). Leitura tolerante: JSON inválido/ausente → lista vazia sem travar.
- `addons.json` é o mesmo caminho pedido no spec (`/data/kaoscine/addons.json`).
- Nada de KaosCine grava em `/data/ps4cast_*`.

## 8. Controles (mapa completo)

Seletor de modo: D-Pad/Analógico esq/dir escolhe; X abre; Options → sair; Círculo fecha diálogo.

Cinema, ocioso:
- D-Pad / analógico esquerdo: navegar sidebar, grade, listas, detalhes, streams, addons.
  Analógico = repetição por limiar 0.5 com borda e auto-repeat (~350 ms).
- X: seleciona (aba, pôster, assistir, stream, adicionar addon, salvar teclado, tema).
- Círculo: volta um nível; na raiz volta ao seletor de modo.
- L1/R1: aba anterior/próxima (Filmes → Séries → TV ao Vivo → Buscar → Addons).
- Quadrado: alterna catálogo (na grade) / ativa-desativa addon (aba Addons) / favorito (TV).
- Triângulo: abre teclado (Buscar, Addons; nas demais abas pula para Buscar).
- L2/R2: catálogo anterior/próximo na grade (alternativa ao Quadrado); bouquet anterior/próximo na TV.
- Options: menu "Sair do app" (ocioso); dentro do player abre o menu de opções existente.

Player cinema: X pausa/continua; Círculo para; Esquerda/Direita ±15 s; L1/R1 ±60 s; Quadrado
reinicia; Options menu; Triângulo nada.

Modo PS4 Cast: igual ao PS4 Cast de hoje (D-Pad lista, X tocar, Círculo voltar/parar, L1/R1
canal no IPTV, Quadrado favorito, Options opções, Triângulo sair), mais Options ocioso → menu
"Voltar ao seletor / Sair".

## 9. Build, CI e entrega

- Fork `DriNGK-777/KaosCine-PS4`; commits pequenos e descritivos; `docs/` atualizado.
- `app/Makefile`: `VERSION=01.00`, `TITLE=KaosCine`, `TITLE_ID=KCPS00001`,
  `CONTENT_ID=IV0000-KCPS00001_00-KAOSCINE00000001`, `SYSTEM_VER` 0x05050000
  (`--type Integer --value 0x05050000`), `PAID` e `AUTHINFO` como estão.
  `build.sh`: copia saída para `dist/KaosCine_PS4_13.52.pkg`; mantém `WERROR=1` opcional.
- `app/sce_sys/icon0.png` novo (ícone KaosCine 512x512, mesmo formato do atual) e
  `pic1.png`/`pic0.png` opcionais se o PkgTool aceitar; `TITLE` e arte sem referências ao PS4 Cast.
- Ajustes Linux (detecção por `uname -s`) em `portlibs/build-bearssl.sh`,
  `portlibs/build-ffmpeg-616.sh` e `scripts/fetch-toolchain.sh` (`sha256sum`/`shasum`),
  `LLVM`/`LLD` apontando para o clang/lld do sistema no Linux. `build.sh` precisa aceitar
  toolchain em `$OO_PS4_TOOLCHAIN` (CI extrai em `oo/`).
- Workflow `.github/workflows/build.yml`: mantém job `macos-14` atual e adiciona job
  `ubuntu-24.04` (apt: clang, lld, nasm, python3, curl, xz-utils), cache de `portlibs/src` e
  dos libs construídos, roda testes host e gera artefato `KaosCine_PS4_13.52.pkg`.
  Critério de pronto: o job Linux fica verde e o `.pkg` é baixado do artefato. Se o
  `PkgTool.Core` Linux falhar por runtime, usar contêiner `mcr.microsoft.com/dotnet/runtime`
  ou cair para o job macOS (que já funciona) e registrar a decisão no README.
- README do fork: como instalar no 13.52 (Package Installer do GoldHEN), como compilar
  (CI e local), mapa de controles, onde ficam addons/cache, aviso de que o app não fornece
  conteúdo e que addons são responsabilidade do usuário, créditos ao PS4 Cast original e
  licença herdada.
- **PKG privado** (repo privado `DriNGK-777/KaosCine-PS4-private`, que não é fork público):
  branch `private` = `main` público + commit que adiciona `app/src/kc_private_addons.h`
  (gitignored no repo público). Workflow idêntico ao público; `build.sh` detecta o header e
  nomeia a saída `dist/KaosCine_PS4_13.52_private.pkg` (override por `KC_PKG_NAME`). O artefato
  privado só existe no repo privado; nunca é anexado a release pública. Mesmo `TITLE_ID` do
  público: instalar o privado substitui o público no console, preservando `/data/kaoscine`.
  Sincronização: `main` local (sem o header rastreado) → merge em `private` → push `priv
  private:main`. A URL do manifest privado nunca é impressa em log, commit, plano ou UI.

## 10. Testes

- **Host (Linux/preview, sem PS4):** novos testes em `tests/host/` para: parse de manifest
  (válido, sem catalog, sem stream, inválido, `resources` como string e como objeto, `idPrefixes`),
  junção base+path, montagem de extra (`search=`, `genre=&skip=`), id de episódio de série e
  lista `videos[]` do meta, filtro de stream direto (aceita http/https; rejeita magnet, infoHash,
  externalUrl, string vazia), `addons.json` ida-e-volta (inclui arquivo ausente/corrompido e
  addon sem cache de manifest), chave de cache e limite de arquivos, estado do teclado
  (inserir, backspace, limite, concluir), matemática da grade (navegação e rolagem), host de
  URL (`kc_url_host`: só host[:porta], nunca caminho/token). Rodam no job de CI.
- **Preview visual:** os PNGs de referência 1920x1080 em `docs/superpowers/specs/mockups/` são a
  conferência visual; um modo "kaoscine" no `tools/uipreview.c` fica opcional/pós-v1 (o preview
  host existente continua compilando para as telas do PS4 Cast).
- **Checklist de hardware** em `docs/kaoscine-ps4-teste.md`: instalar via GoldHEN 13.52, abrir
  KaosCine, adicionar addon, navegar catálogo, buscar, abrir detalhes, listar streams, tocar
  HLS e MP4, testar botões do player, trocar para PS4 Cast e enviar cast do celular.

## 11. Riscos e questões conhecidas

- **Codecs:** streams Stremio variam muito. Só H.264 (HW) e codecs com decodificador de software
  no build atual do FFmpeg tocam; MKV/HEVC/AC3 funcionam quando o container/codec é aceito pela
  engine existente (mesma matriz do PS4 Cast). Não é possível garantir todo stream de addon.
- **Estabilidade em 13.52:** PS4 Cast foi testado em 11.00; 13.52 usa o mesmo userland do
  OpenOrbis, mas só o teste no console confirma.
- **Memória:** grade + pôsteres + FFmpeg no mesmo processo; orçamento de memória para pôsteres
  fica em ~48 slots (≈26 MB) e cache em disco limitado; se o console reclamar, reduzir.
- **IME nativo:** o header `ImeDialog.h` do OpenOrbis v0.5.4 tem `sceImeDialogInit` com dois
  parâmetros e `OrbisDialogResult` sem o texto digitado; por isso o teclado na tela é o caminho
  principal e o IME nativo fica atrás de `IME_NATIVE=1`, sem entrar no build padrão.
- **Addons que exigem proxy/torrent** (ex.: streams só via Stremio server) não tocam por
  design (só links diretos).
- **TLS antigo:** alguns hosts exigem TLS 1.3 ou cifras que o BearSSL não tem; o fallback
  SceHttp cobre parte; hosts que falham nos dois ficam listados com erro visível na UI.
- **Addon privado:** o token está no caminho da URL. Se vazar (print, log, repo), precisa ser
  trocado no provedor e o `kc_private_addons.h` atualizado no repo privado. O repo
  `KaosCine-PS4-private` precisa continuar privado: artefatos de CI de repo público são
  baixáveis por qualquer pessoa.
- **Catálogos `tv` de addons** (ex.: o addon privado declara `types: [movie, series, tv]`): a v1
  só consulta `movie` e `series`; TV ao Vivo é a lista local/IPTV. Nomes de catálogo com emoji
  aparecem com `?` na fonte bitmap (cosmético). O addon privado não declara catálogo com extra
  `search`, então a aba Buscar só acha resultados de outros addons com busca.

## 12. Em aberto / decisões do construtor

- Nomes e divisão exata dos arquivos novos, desde que a lógica pura (addons, filtro, cache,
  teclado, grade) fique separada da camada Orbis para os testes host.
- Textos finais em português e detalhes visuais finos (ícones, espaçamentos), seguindo o tema.
- Se `libSceImeDialog` linkar já na primeira tentativa, não é preciso manter o teclado na tela
  além do fallback mínimo.
- Escolha de `ASEG_CH_BG` vs `ASEG_CH_UI` para o worker de addons (não pode ser canal de vídeo).
- Arte do ícone (pode ser gerada como SVG/PNG simples com wordmark KaosCine).
