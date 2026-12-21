#!/bin/bash
# Monta um AppImage tipo 2 de teste. Uso: appimage-fixture.sh RUNTIME SAÍDA NOME VERSÃO [compressão]
# Ao ser executado, ele cria /tmp/pstore-executado-VERSÃO (prova de que rodou).
set -e
D="$(mktemp -d)"; ICON="$(dirname "$0")/../assets/icons/pstore-128.png"
mkdir -p "$D/root/usr/share/icons"
printf '#!/bin/sh\necho ok > /tmp/pstore-executado-%s\n' "$4" > "$D/root/AppRun"; chmod +x "$D/root/AppRun"
printf '[Desktop Entry]\nType=Application\nName=%s\nComment=Aplicativo de teste\nExec=teste\nIcon=teste\nCategories=Office;\nX-AppImage-Version=%s\n' "$3" "$4" > "$D/root/teste.desktop"
cp "$ICON" "$D/root/usr/share/icons/teste.png"
ln -s usr/share/icons/teste.png "$D/root/teste.png"; ln -s teste.png "$D/root/.DirIcon"
mksquashfs "$D/root" "$D/fs" -root-owned -noappend -comp "${5:-zstd}" >/dev/null
cat "$1" "$D/fs" > "$2"; chmod 644 "$2"
