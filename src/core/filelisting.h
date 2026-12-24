// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// Conteúdo de pastas e locais do computador para o seletor de arquivos. Só leitura, sem
// abrir nem executar nada.
namespace FileListing {

struct Item
{
    QString name, path;
    bool dir = false;
    qint64 size = 0;
    QDateTime modified;
};

// Pastas primeiro, depois arquivos, em ordem natural ("App 2" antes de "App 10"). Arquivos
// ocultos ficam de fora. appImagesOnly: só pastas e arquivos .AppImage.
QList<Item> list(const QString &folder, bool appImagesOnly, bool *readable = nullptr);

struct Place
{
    QString name, path;
    QString kind;              // home, downloads, root, device
};
// Pasta pessoal, Downloads (se existir), sistema de arquivos e dispositivos montados
QList<Place> places(const QString &home, const QString &downloads);
// Ponto de montagem de um dispositivo externo (pendrive, HD, cartão)
bool isExternalMount(const QString &mountPoint, const QString &device);

bool isAppImageName(const QString &name);

}   // namespace FileListing
