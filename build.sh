#!/bin/sh
# Сборка AutoClicker.exe с помощью MinGW-w64 (Linux или MSYS2 на Windows).
set -e
cd "$(dirname "$0")"
mkdir -p build
x86_64-w64-mingw32-windres -c 65001 -I src src/app.rc -O coff -o build/app.res
x86_64-w64-mingw32-gcc -O2 -s -Wall -Wextra -municode -mwindows -static \
    src/main.c build/app.res -o build/AutoClicker.exe -lcomctl32 -lwinmm
echo "Готово: build/AutoClicker.exe"
