#!/bin/bash
# Cria um repositório Flatpak local e assinado, com aplicativos fictícios, para testar busca,
# agrupamento, instalação, atualização e remoção sem internet. Uso: flatpak-fixture.sh PASTA [VERSÃO]
# Os programas são só um "echo"; os identificadores reais (VLC, GIMP) servem para testar o
# agrupamento com o catálogo do APT.
set -e
export LC_ALL=C.UTF-8
OUT="$1"; VERSION="${2:-1.0}"
mkdir -p "$OUT/gpg"; chmod 700 "$OUT/gpg"
export GNUPGHOME="$OUT/gpg"
if [ ! -f "$OUT/key.gpg" ]; then
    gpg --batch --quiet --passphrase '' --quick-gen-key pstore-teste@example.invalid ed25519 sign never
    gpg --batch --quiet --export > "$OUT/key.gpg"
fi
KEY=$(gpg --list-keys --with-colons | awk -F: '/^fpr/{print $10; exit}')
SIGN="--gpg-sign=$KEY --gpg-homedir=$OUT/gpg"
ARCH=$(flatpak --default-arch)

if [ ! -d "$OUT/repo" ]; then
    R="$(mktemp -d "$OUT/runtime.XXXXXX")"; mkdir -p "$R/files/bin" "$R/files/etc"
    cp /bin/busybox "$R/files/bin/sh" 2>/dev/null || cp "$(command -v dash)" "$R/files/bin/sh"
    printf '[Runtime]\nname=org.example.Platform\nruntime=org.example.Platform/%s/1\nsdk=org.example.Platform/%s/1\n' "$ARCH" "$ARCH" > "$R/metadata"
    flatpak build-export --runtime --files=files $SIGN "$OUT/repo" "$R" 1 >/dev/null
fi

app() { # id nome resumo página categoria cor
    local D; D="$(mktemp -d "$OUT/app.XXXXXX")"        # pasta nova a cada vez; nada é apagado
    mkdir -p "$D/files/bin" "$D/files/share/app-info/xmls" "$D/files/share/app-info/icons/flatpak/128x128" \
             "$D/export/share/applications" "$D/export/share/icons/hicolor/128x128/apps"
    printf '#!/bin/sh\necho %s\n' "$1" > "$D/files/bin/app"; chmod +x "$D/files/bin/app"
    head -c 300000 /dev/urandom > "$D/files/share/dados"
    printf '[Application]\nname=%s\nruntime=org.example.Platform/%s/1\nsdk=org.example.Platform/%s/1\ncommand=app\n' "$1" "$ARCH" "$ARCH" > "$D/metadata"
    convert -size 128x128 xc:none -fill "$6" -draw 'roundrectangle 8,8 120,120 28,28' "$D/export/share/icons/hicolor/128x128/apps/$1.png"
    cp "$D/export/share/icons/hicolor/128x128/apps/$1.png" "$D/files/share/app-info/icons/flatpak/128x128/"
    printf '[Desktop Entry]\nType=Application\nName=%s\nExec=app\nIcon=%s\nCategories=%s;\n' "$2" "$1" "$5" > "$D/export/share/applications/$1.desktop"
    gzip -c > "$D/files/share/app-info/xmls/$1.xml.gz" <<XML
<?xml version="1.0" encoding="UTF-8"?>
<components version="0.8" origin="flatpak">
<component type="desktop"><id>$1.desktop</id><name>$2</name><summary>$3</summary>
<description><p>Aplicativo fictício do repositório de testes da PStore.</p></description>
<icon type="cached" height="128" width="128">$1.png</icon><categories><category>$5</category></categories>
<url type="homepage">$4</url><project_license>MIT</project_license><releases><release version="$VERSION" timestamp="1760000000"/></releases>
<launchable type="desktop-id">$1.desktop</launchable></component></components>
XML
    flatpak build-export $SIGN "$OUT/repo" "$D" stable >/dev/null
}
app org.videolan.VLC   "VLC media player" "Reproduz vídeos e músicas (teste)" "https://www.videolan.org/vlc/" AudioVideo "#ff8800"
app org.gimp.GIMP      "GIMP" "Edição de imagens (teste)" "https://www.gimp.org" Graphics "#7a6a58"
app org.example.Vlcnotes "VLC Notes" "Nome parecido, aplicativo diferente (teste)" "https://example.invalid/vlcnotes" Office "#3189db"
app org.example.Somente "Somente Flatpak" "Só existe em Flatpak (teste)" "https://example.invalid/somente" Utility "#28c840"
flatpak build-update-repo --title="Repositório de testes" $SIGN "$OUT/repo" >/dev/null
echo "Repositório: $OUT/repo (versão $VERSION)"
