#!/bin/sh
# Gera o pacote .deb da PStore (rodar dentro da pasta do projeto, no Debian 13, como usuário comum).
set -e
cd "$(dirname "$0")"

# Evita erro de "relógio" quando o zip veio de outro computador
find . -type f -exec touch {} +

if ! dpkg -s qml6-module-perspicio-ui >/dev/null 2>&1; then
    echo "Falta o Perspicio UI. Gere e instale primeiro (na pasta do perspicio-ui):"
    echo "    ./build-deb.sh && sudo apt install ../qml6-module-perspicio-ui_*.deb"
    exit 1
fi

sudo apt install -y build-essential debhelper dpkg-dev fakeroot cmake ninja-build pkgconf \
    qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools \
    libappstream-dev libflatpak-dev libglib2.0-dev libsqlite3-dev libqt6sql6-sqlite squashfs-tools

dpkg-buildpackage -us -uc -b

DEB="../pstore_$(dpkg-parsechangelog -S Version)_$(dpkg --print-architecture).deb"
echo
echo "Pronto: $DEB"
echo "Instalar:  sudo apt install $DEB"
echo "Na primeira vez, abra a PStore e use  menu ⋯ > Atualizar catálogos."
