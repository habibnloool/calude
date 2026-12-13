# Rhythm Test v20 - handoff

## Summary
v20 = v19 + certificate built into the app. Includes adjustable note size (v18) and ca fallback (v19).
NOT hardware tested; NOT compiled with VitaSDK (unavailable in the sandbox; host `gcc -fsyntax-only` with stub headers only).

## Problem history
- v18 VPK: online broke, "Network error: problem with the ssl ca cert (path? access rights?)" (curl error 77) => app0:cacert.pem not readable.
- v19 (fallback to ux0:data/rhythm/cacert.pem, copy made at startup from app0) still failed with the same error, which means
  app0:cacert.pem was not readable at startup, so the VPK being installed has no cacert.pem. Exactly why is unknown:
  the user's build/packaging process is unconfirmed (source zips contain cacert.pem and build.sh packs it; earlier VPKs
  were supplied precompiled by Claude, so the user may have built differently or not with build.sh).

## Changes (vs v19)
- cacert_data.h (new, generated from cacert.pem): the certificate bundle as a C byte array compiled into the executable.
- online.h: `keep_ca_copy()` - if app0:cacert.pem is unreadable, writes the embedded bundle to ux0:data/rhythm/cacert.pem
  (rewritten if size differs). `ca_file()` prefers app0 then that file. Error hint shortened to "(cacert)".
- build.sh: no longer fails if the VPK lacks cacert.pem (prints a note). Title "Rhythm Test 20".
- If cacert.pem is ever updated, regenerate cacert_data.h (hex byte array of the file, see its first lines).
- Everything else unchanged.

## Test checklist (not yet done)
- Online list/download works with this VPK. A ux0:data/rhythm/cacert.pem (~170 KB) appears after first launch.
- Options (START), note size, songs and settings preserved.
