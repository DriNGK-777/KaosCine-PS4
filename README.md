# KaosCine

KaosCine is a native PS4 homebrew app for jailbroken consoles (FW 13.52, GoldHEN). It boots to a two-card selector:

- **KaosCine**: cinema UI for Stremio-compatible addons (movies/series/catalog/search/streams) plus Live TV.
- **PS4 Cast**: original receiver mode (phone/PC cast URL, uploads, browser helper, DLNA flow kept).

> Educational/homebrew use only. No content is provided. Use only media/addons you own or are legally allowed to access.

## Install (PS4 13.52 + GoldHEN)

1. Install GoldHEN 2.4b18.11+.
2. Copy dist/KaosCine_PS4_13.52.pkg to USB (exFAT) or serve it over HTTP.
3. Install with Package Installer.
4. Launch **KaosCine**.

The .pkg is fake-signed/fself for jailbroken consoles and will not install on stock PS4.

## Controls (DS4)

### Boot selector
- D-Pad / Left stick: choose KaosCine or PS4 Cast
- X: open selected mode
- Options: exit dialog (Circle cancel)

### KaosCine
- D-Pad / Left stick: navigate
- X: confirm / open / play
- Circle: back (root goes to selector)
- L1/R1: switch tabs
- L2/R2 or Square: switch catalog (Movies/Series)
- Triangle: search
- Options: exit dialog
- In player: X pause/resume, Circle stop/back, Left/Right seek 15s, L1/R1 seek 60s, Square restart, Options menu

### PS4 Cast mode
- Circle: back to selector (idle)
- Options: menu (idle)
- Square: pairing (idle) / favorite (Live TV)
- Triangle: stop/exit player (cast player)

## Addons

KaosCine uses Stremio addon manifests/catalog/meta/stream endpoints.

- Add from **Addons** tab with .../manifest.json URL (on-screen keyboard).
- Store: /data/kaoscine/addons.json
- Manifest cache: /data/kaoscine/manifests/
- Poster/image cache: /data/kaoscine/cache/
- Supported playback: direct http:// / https:// URLs only (HLS/direct files). magnet:, infoHash, externalUrl, and ehaviorHints.proxyHeaders sources are ignored.
- UI shows addon host only (never full URL/token).

## Live TV

Live TV reuses the existing PS4 Cast TV data paths (/data/ps4cast_*) and channel/EPG/logo pipeline. KaosCine renders it in the cinema UI.

## Build

CI builds pkg-linux (required) and optional macOS pkg (MACOS_PKG_ENABLED=true repo var).

Local (Linux/macOS toolchain env):
`ash
./portlibs/fetch.sh
./portlibs/build-bearssl.sh
./portlibs/build-ffmpeg-616.sh
./scripts/fetch-toolchain.sh
./build.sh WERROR=1
`

Host tests:
`ash
make -C tests/host test
`

## Private build (separate private repo)

Public repo never contains the private addon URL/token. Private builds come from DriNGK-777/KaosCine-PS4-private branch main (private mirror branch used for private CI):

- Private repo adds pp/src/kc_private_addons.h (gitignored in public repo) with the private addon manifest URL seed.
- kc_addons_init() seeds it into /data/kaoscine/addons.json only if missing (does not overwrite user enable/disable choice).
- Build output name becomes dist/KaosCine_PS4_13.52_private.pkg when the private header is present.
- Same TITLE_ID as public build: installs over public build and preserves /data/kaoscine.

Sync private build after public changes:
`ash
# in private build workspace
# merge/update from public main, keep private seed commit, push private main
`

Never commit private addon URL/token to the public repo, never attach private .pkg to public releases, never show full private URL in UI/logs.

## Limitations

- FFmpeg/codec support follows the bundled PS4 Cast FFmpeg 6.1.6 build.
- TLS verification is relaxed for addon/media fetch compatibility on PS4.
- Catalog 	v addon entries are not surfaced as a separate catalog type in v1.
- Search depends on addon support (search extra).
- No torrent/P2P playback.

## Credits / License

- Base project: darkwitchblade/ps4-cast
- cJSON (MIT, see pp/src/cJSON.LICENSE)
- FFmpeg, BearSSL, stb_image, OpenOrbis
- License inherited from this fork's upstream project files.