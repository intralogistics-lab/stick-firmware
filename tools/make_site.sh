#!/bin/sh
# 설치 페이지에 올릴 폴더(site/)를 만든다. 먼저 `pio run` 으로 빌드해 둔다.
#   tools/make_site.sh            → site/
#   cd site && python3 -m http.server 8000   → http://localhost:8000 에서 미리 보기
set -e
cd "$(dirname "$0")/.."
BUILD=.pio/build/sticks3
BOOT_APP0="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"
for f in "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" "$BOOT_APP0"; do
  [ -f "$f" ] || { echo "없음: $f  (pio run 을 먼저 실행하세요)"; exit 1; }
done
rm -rf site
mkdir -p site/fw
cp -R web/. site/
cp "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" site/fw/
cp "$BOOT_APP0" site/fw/boot_app0.bin
# 페이지에 보이는 버전은 빌드한 날짜와 시각(한국 시간). commit 은 문의가 왔을 때 대조하는 용도로만 적어 둔다
VERSION="$(TZ=Asia/Seoul date +%Y-%m-%d\ %H:%M)"
COMMIT="$(git rev-parse --short HEAD 2>/dev/null || echo local)"
# 설정이 저장된 영역(0x9000~)은 건드리지 않도록 네 파일을 각자 자리에 쓴다
cat > site/fw/manifest.json <<JSON
{
  "version": "$VERSION",
  "commit": "$COMMIT",
  "chip": "ESP32-S3",
  "files": [
    { "path": "fw/bootloader.bin", "address": 0 },
    { "path": "fw/partitions.bin", "address": 32768 },
    { "path": "fw/boot_app0.bin", "address": 57344 },
    { "path": "fw/firmware.bin", "address": 65536 }
  ]
}
JSON
echo "site/ 준비됨 (버전 $VERSION)"
