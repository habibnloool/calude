# Rhythm Test v18 - handoff

## Summary
v18 = v17 + adjustable note size. Built on the v17 source (nothing removed). NOT hardware tested; NOT compiled with VitaSDK
(sandbox could not reach vitasdk.org). Only a host `gcc -fsyntax-only` check against stub headers passed.
No VPK was produced; the user builds with `sh build.sh` on Nobara (VITASDK set).

## Changes (vs v17)
- game.c
  - New globals/helpers: `note_size` (percent, 30..150, step 5, default 100), `NSIZE_MIN/MAX/DEF`, `NK` (= size/100),
    `set_size()`, `size_input()` (hold-to-repeat), `save_size()` -> ux0:data/rhythm/size.txt,
    `trail_f()`, `arrow_f()`, `trim()` (slide-trail inset, arrow scale).
    (Named NSIZE_* because SIZE_MAX clashes with stdint.h.)
  - Note drawing moved out of play() into `draw_note(const Note*, double now)` (identical logic, now shared with options preview).
    Hold trail inset uses `trim()`.
  - In play(): Square = thinner, Triangle = thicker; saved on exit if changed; HUD hint line shows size.
- fx.h `draw_head()`: glow/body/white core/end caps/arrow use thickness factor k = NK (k=1 reproduces v17 numbers exactly).
  Only depth (up/down) changes; left/right edges stay on the lane.
- skin.h: `skin_note` depth uses k, caps shrink slightly below 100%; `skin_arrow` width/offset scaled; `skin_connector` uses `trim()`.
- online.h: new `options_menu()` (START in song list): Note size (slider + live preview), Note speed, Sound packs, Skins.
  Triangle resets size. Size loaded from size.txt at startup. SELECT still opens skins. Footer text says "START options".
- build.sh: title "Rhythm Test 18". CHANGES-v18.txt added.
- Hit detection, timing, chart parsing, lane geometry, downloads, deletion, speed, sound/skin loading: untouched.

## Known issue reported after delivery
User reports ALL online functions stopped working in v18 (song list, downloads, packs, etc).
Investigation so far (no cause found):
- diff of online.h v17->v18 touches no network code (http/download/load_page/asset_menu unchanged);
  only options_menu added, size load at startup, START now opens options_menu, footer text.
- cacert.pem identical to v17 and contains current roots (ISRG, GTS, DigiCert G2, USERTrust, SSL.com).
- Unverified suspects: (1) server/network problem independent of the app (check whether v17 also fails now),
  (2) memory pressure from the extra 6-note static preview buffer (~43 KB BSS) alongside the 160 MB heap,
  (3) something in the user's build environment.
Needed from user: the exact red status text on the song list (e.g. "Network error: ...", "Empty reply", "Server sent 0 levels"),
and whether v17 VPK still works online on the same Vita/network.
Next version (v19) should fix online and ship its own handoff.

## Test checklist for the user (not yet done)
- Online list/download/play. Options menu opens with START and returns. Size slider changes preview, persists after restart.
- In-game Square/Triangle resize; 30% still readable; skin caps look right with Next SEKAI skin.
