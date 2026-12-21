#!/bin/sh
# Compila e roda os testes sem empacotar (desenvolvimento). Resultado em ./build/pstore
set -e
cd "$(dirname "$0")"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo "$@"
cmake --build build
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
echo "Pronto: ./build/pstore"
