#!/bin/sh
# SPDX-License-Identifier: MIT
# O compilador de QML remove leituras sem uso, como em "{ Store.revision; return Store.x() }", e a
# ligação deixa de acompanhar a mudança. O valor lido precisa participar da expressão:
# "Store.revision >= 0 ? Store.x() : []".
if grep -rnE '(^|[;{])[[:space:]]*[A-Z][A-Za-z]*\.[A-Za-z]+[[:space:]]*;' "$1"; then
    echo "Leitura sem uso: o compilador de QML a descarta." >&2
    exit 1
fi
