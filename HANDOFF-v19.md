# Rhythm Test v19 - handoff

## Summary
v19 = v18 (adjustable note size, see HANDOFF-v18.md) + fix for online breaking with
"Network error: problem with the ssl ca cert (path? access rights?)" (curl error 77).
NOT hardware tested; NOT compiled with VitaSDK (not available in the sandbox; host `gcc -fsyntax-only` with stub headers only).

## Diagnosis
- v17 VPK works online; v18 VPK did not. v18 changed no network code and the source zip contains an identical cacert.pem.
- Error 77 means libcurl could not open CAINFO "app0:cacert.pem", i.e. the VPK the user installed had no cacert.pem inside.
  Most likely cause: the VPK was built in a way that skipped the `-a ../cacert.pem=cacert.pem` step
  (e.g. build.sh run from another directory, so ../cacert.pem pointed elsewhere, or an old/other VPK installed). Not confirmed.

## Changes (vs v18)
- online.h: `ca_file()` uses app0:cacert.pem if readable, else ux0:data/rhythm/cacert.pem. `keep_ca_copy()` copies the bundled file to
  ux0:data/rhythm/cacert.pem at startup (only if absent), so a later VPK built without it still works. Network error text for
  curl errors 77/60 now hints that cacert.pem may be missing.
- build.sh: cd to its own folder (works from any directory), refuses to run if cacert.pem is missing, deletes the old VPK first,
  lists cacert/eboot from the VPK at the end and fails if cacert.pem is not inside. Title "Rhythm Test 19".
- Everything else unchanged from v18.

## Manual workaround for a v18-style VPK (no rebuild)
Copy cacert.pem from the source folder to ux0:data/rhythm/cacert.pem on the Vita - v19 reads it as a fallback. (v18 does not.)

## Test checklist (not yet done)
- Build prints cacert.pem inside the VPK; online list/download/play works; Options (START) + note size still work.
- Settings/songs preserved over install.
