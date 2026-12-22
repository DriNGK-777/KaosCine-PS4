# Task 14 report - addons tab

## Status
DONE (after 2 compile fixes)

## What was implemented
- kc_addons.h/.c: added kc_addon_find(url) (mutex-guarded exact URL lookup).
- ui_kaoscine.c: addons tab state/input/draw (add line + addon list + remove confirm + IME add flow + KC_REQ_MANIFEST toast), addon hints, confirm-exit guard, removed unused placeholder renderer.

## Commits
- 4937a62 feat: KaosCine addons tab (add, toggle, remove)
- 3119a25 fix: ui_hints arg count in addons confirm
- 5ed8440 fix: remove unused placeholder renderer

## CI
- 50994107576 (4937a62): failed (ui_hints arg count).
- 50994507730 (3119a25): failed (unused draw_placeholder).
- 50995034870 (5ed8440): success (pkg-linux green).

## Concerns
- Addon remove does not immediately refresh catalog/search caches; acceptable for v1.
- No explicit scroll indicator for search grid; not required.