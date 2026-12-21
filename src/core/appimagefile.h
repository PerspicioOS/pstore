// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>
#include <QString>

// Leitura de um arquivo AppImage SEM executá-lo. O formato é identificado pelos bytes do
// arquivo; os metadados saem do SquashFS embutido, com o unsquashfs, numa pasta temporária.
namespace AppImageFile {

struct Info
{
    bool valid = false;
    int type = 0;                // 1 (ISO 9660, antigo) ou 2 (SquashFS)
    bool compatible = true;      // mesma arquitetura deste computador
    bool needsFuse2 = false;     // usa libfuse2 e ela não está instalada
    QString name;                // do .desktop interno; senão, do nome do arquivo
    QString version;
    QString versionSource;       // "desktop", "filename" ou vazio
    QString comment;
    QString categories;
    QString wmClass;
    QByteArray icon;             // PNG ou SVG; vazio se não houver
    QString iconSuffix;          // "png" ou "svg"
    qint64 size = 0;
    QByteArray sha256;           // hexadecimal
    QString error;
};

// Confere só o cabeçalho (rápido): devolve 0 se não for AppImage
int detectType(const QString &path);
// Posição do SquashFS: fim do executável ELF; -1 se o cabeçalho for inválido
qint64 payloadOffset(const QString &path);
// Lê tudo, inclusive a soma SHA-256. Demorado para arquivos grandes: usar fora da interface
Info read(const QString &path);
QString versionFromFileName(const QString &fileName);
QString nameFromFileName(const QString &fileName);

}   // namespace AppImageFile
