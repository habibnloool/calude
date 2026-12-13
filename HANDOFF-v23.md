# Rhythm Test v23 - handoff

## Summary
v23 = v22 + certificates loaded one-by-one through an OpenSSL callback instead of libcurl's own CA loader.
Contains note size (v18), embedded cert bundle (v20), diagnostics + HTTPS check switch (v21). See HANDOFF-full-v22.md for history.
NOT hardware tested; NOT compiled with VitaSDK (not available in sandbox; host gcc -fsyntax-only with stub headers only).

## Evidence that led here
- v22 on user's Vita (check ON): "Network error 77 ... error adding trust anchors from certificate blob: 77 | CA memory, app0 ok, card ok |
  libcurl/8.17.0 openssl/1.1.1 zlib/1.3.2 zstd/1.5.7". So file AND memory loading fail inside libcurl's OpenSSL trust-store code.
- Checked cacert.pem on the sandbox: 114 certs, all unique, all parse, none expired, no stray text. So the bundle is not obviously bad;
  the cause is in the user's OpenSSL 1.1.1 / libcurl 8.17 build (some cert rejected, or lock/memory/pthread problem - unknown).
- User's build adds -lpthread -lSceKernelThreadMgr_stub -lSceProcessmgr_stub and --defsym=__sce_headroom=0x10000 (BUILD-NOTES.md); possible relevance unproven.

## Changes (vs v22)
- online.h: includes openssl/ssl.h pem.h x509.h err.h. New ca_load_cb() registered with CURLOPT_SSL_CTX_FUNCTION: reads the embedded bundle
  (cacert_data.h) with PEM_read_bio_X509 and X509_STORE_add_cert on the connection's store, skipping certs that fail (duplicates counted as ok),
  counting added/total and keeping the first error string. CURLOPT_CAINFO / CAINFO_BLOB are no longer set.
- Grey diagnostic line now: "<curl error buffer> | certs added N of M <first error>". Tells whether OpenSSL can add any/all certs.
- build.sh title "Rhythm Test 23". ca_file()/keep_ca_copy() remain (card copy still written) but are no longer used for verification.
- Insecure switch unchanged (user's saved value persists).

## Next steps
- User: build v23, HTTPS check ON, reload. If it works, done.
- If it fails: read "certs added N of M". N=0 => OpenSSL cannot add any cert (lock/memory/thread issue in user's build - investigate pthread/headroom flags,
  or heap size). 0<N<M => only some certs bad; trim bundle. M=0 => PEM read failing. Possibly callback not run (curl not using OpenSSL as expected).
- Possible later: replace old bundle with a short current one; keep insecure switch as fallback.
