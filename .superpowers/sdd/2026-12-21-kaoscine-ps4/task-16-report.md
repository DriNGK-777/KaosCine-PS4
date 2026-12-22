# Task 16 report - docs and final verification

## Status
DONE

## What changed
- README.md: KaosCine + PS4 Cast instructions, controls, addons, build, private-build policy.
- docs/kaoscine-ps4-teste.md: PS4 hardware checklist.
- .github/workflows/build.yml: bash-invoked scripts for Linux CI reliability.
- docs/superpowers/plans/2026-12-21-kaoscine-ps4.md: removed literal private host/URL from public text.

## Verification
- Public CI green for build commit: 50998259794 (780359a) success.
- Docs CI: 51003826124 (973441c) watch in progress at report time.
- Private CI green: 51001535693 (fc63ec8, private repo) success.
- git ls-files app/src/kc_private_addons.h empty on public main.
- Public tracked source/docs contain no private addon host/URL literal.

## Remaining manual validation
- Real PS4 13.52 + GoldHEN hardware checklist in docs/kaoscine-ps4-teste.md.