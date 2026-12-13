# Rhythm Test v21 - handoff

## Summary
v21 = v20 + network diagnostics + opt-in "HTTPS certificate check" switch. Contains note size (v18), cert fallback (v19), embedded cert (v20).
NOT hardware tested; NOT compiled with VitaSDK (unavailable in the sandbox; host `gcc -fsyntax-only` with stub headers only).

## Problem history
- v17 VPK works online. v18, v19, v20 (all built by the user) fail online with the SSL CA cert error (curl 77).
- v18 changed no network code. v20 embeds the cert and writes it to ux0:data/rhythm/cacert.pem, yet user reports it is still broken
  (exact text for v20 not given), so a simply missing file is not a sufficient explanation.
- Strongest remaining hypothesis: the user's own build environment (newer/different libcurl/OpenSSL in their VitaSDK than whatever built v17)
  rather than the source. v17 VPK was supplied prebuilt earlier; it is UNCONFIRMED whether the user's own build of the v17 source works online.
  Test needed: build the original v17 source on the user's machine and try online.

## Changes (vs v20)
- online.h: failed requests now record CURLOPT_ERRORBUFFER text, whether app0:cacert.pem / ux0 copy are readable, and curl_version();
  shown in small grey text above the status line on the song list ("Network error N: ...").
- New Options row "HTTPS certificate check" (ON default). OFF sets CURLOPT_SSL_VERIFYPEER/VERIFYHOST = 0 (less safe; saved in
  ux0:data/rhythm/insecure.txt). Intended as a workaround/diagnostic for broken CA handling in the user's build.
- Options screen now 5 rows; panel taller; preview notes drawn after the panel; hold preview shorter.
- build.sh title "Rhythm Test 21".

## Next steps
- Get the on-screen diagnostic text from the user; test whether OFF makes online work (=> CA loading problem in their libs).
- Ask the user to build v17 source themselves to confirm the environment hypothesis.
- If libs are at fault, consider CURLOPT_CAINFO_BLOB or loading certs another way, or pinning/using the lib version that built v17.
