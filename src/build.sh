#!/bin/sh
set -e
cd "$(dirname "$0")"
CXX="${CXX:-g++}"
"$CXX" -std=c++20 -Os -s -Wall -Wextra -Wpedantic -Werror \
  -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -static-libstdc++ -static-libgcc -pthread \
  main.cpp util.cpp xlsx.cpp stealth.cpp catalog.cpp subtitle.cpp server.cpp update.cpp os_posix.cpp \
  -o ../localreel
echo "[INFO] localreel: $(wc -c < ../localreel) bytes"
