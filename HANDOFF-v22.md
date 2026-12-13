# Rhythm Test v22 - handoff

## Summary
v22 = v21 + certificate bundle passed to libcurl from memory (CURLOPT_CAINFO_BLOB) to try to make HTTPS verification work again.
Contains note size (v18), cert fallback (v19), embedded cert (v20), diagnostics + "HTTPS certificate check" switch (v21).
NOT hardware tested; NOT compiled with VitaSDK (unavailable in sandbox; host `gcc -fsyntax-only` with stub headers only).

## Findings
- v17 VPK works online; user-built v18-v20 failed with SSL CA cert error (curl 77), even with the cert embedded/written to ux0.
- v21 test by user: with "HTTPS certificate check" OFF online works. So networking is fine; only loading/using the CA bundle fails
  in the user's build (likely different libcurl/OpenSSL in their VitaSDK than the one that built v17; unconfirmed). The v21 diagnostic text
  (curl version, error buffer) was NOT reported back yet.

## Changes (vs v21)
- online.h http(): if LIBCURL_VERSION_NUM >= 7.77.0, sets CURLOPT_CAINFO_BLOB from the embedded bundle (CURL_BLOB_NOCOPY); if that
  option is unsupported, falls back to CURLOPT_CAINFO file. Diagnostic line shows "CA: memory" or "CA: file".
- build.sh title "Rhythm Test 22". Everything else unchanged. The user's saved setting (insecure.txt = 1) persists, so they must turn the
  check back ON in Options to test this fix.

## Next steps
- User: turn "HTTPS certificate check" ON, reload song list. If it fails, send the grey diagnostic lines + red status.
- If still failing: likely the bundle itself (114 old Mozilla roots; maybe update from a current CA bundle) or the SSL backend's PEM
  parsing; consider a smaller current bundle, or a known-good libcurl. Insecure switch remains as workaround.
