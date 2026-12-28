#!/bin/sh
# 모드 로직 시험 (PC). ArduinoJson 소스 위치를 첫 인자로 준다. 없으면 받아 온다.
set -e
cd "$(dirname "$0")"
AJ="${1:-build/ArduinoJson}"
mkdir -p build
[ -d "$AJ" ] || git clone -q --depth 1 --branch v7.4.3 https://github.com/bblanchon/ArduinoJson "$AJ"
g++ -std=c++17 -Wall -Wno-unused-function -DARDUINOJSON_ENABLE_ARDUINO_STRING=1 -Istubs -I../../src -I"$AJ/src" \
    host_test.cpp ../../src/robot.cpp ../../src/sensor.cpp -o build/host_test
./build/host_test
