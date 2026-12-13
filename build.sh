#!/bin/sh
# Needs VITASDK with libvita2d, curl, openssl, zstd, mpg123, freetype, libpng, libjpeg-turbo, zlib, bzip2.
set -e
cd "$(dirname "$0")"          # always build next to the sources, whatever directory this is run from
export PATH="$VITASDK/bin:$PATH"
[ -f cacert.pem ] || { echo "cacert.pem is missing next to build.sh"; exit 1; }
mkdir -p build && cd build
arm-vita-eabi-gcc -Wl,-q -O2 -Wall ../game.c ../cJSON.c -o app.elf \
  -lvita2d -lfreetype -ljpeg -lcurl -lssl -lcrypto -lzstd -lmpg123 -lbz2 -lz -lm \
  -lSceGxm_stub -lSceDisplay_stub -lSceCtrl_stub -lSceTouch_stub -lSceAudio_stub \
  -lSceSysmodule_stub -lSceCommonDialog_stub -lScePgf_stub -lScePvf_stub -lSceAppMgr_stub \
  -lSceAppUtil_stub -lSceNet_stub -lSceNetCtl_stub -lSceRtc_stub -lSceSysmem_stub \
  -lSceKernelModulemgr_stub -lSceIofilemgr_stub -lSceIme_stub -lSceKernelDmacMgr_stub \
  -lpthread -lSceKernelThreadMgr_stub -lSceProcessmgr_stub
vita-elf-create app.elf app.velf
vita-make-fself -s app.velf eboot.bin
vita-mksfoex -s TITLE_ID=PJVT00001 "Rhythm Test 23" param.sfo
rm -f rhythm-test.vpk
vita-pack-vpk -s param.sfo -b eboot.bin -a ../cacert.pem=cacert.pem rhythm-test.vpk
echo "VPK contents:"; unzip -l rhythm-test.vpk | grep -E "cacert|eboot" || echo "note: cacert.pem not in VPK (the app has its own built-in copy)"
