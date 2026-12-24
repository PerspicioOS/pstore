// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "filelisting.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>

using namespace Qt::StringLiterals;

namespace {
QString tr_(const char *s) { return QCoreApplication::translate("FileListing", s); }

// Ordem natural, igual em qualquer idioma do sistema: números pelo valor ("2" antes de "10"),
// letras sem diferenciar maiúsculas
int naturalCompare(const QString &a, const QString &b)
{
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            qsizetype ei = i, ej = j;
            while (ei < a.size() && a.at(ei).isDigit())
                ++ei;
            while (ej < b.size() && b.at(ej).isDigit())
                ++ej;
            // Sem converter (números longos): zeros à esquerda fora, depois tamanho, depois dígitos
            QStringView na = QStringView(a).mid(i, ei - i), nb = QStringView(b).mid(j, ej - j);
            while (na.size() > 1 && na.front() == u'0')
                na = na.mid(1);
            while (nb.size() > 1 && nb.front() == u'0')
                nb = nb.mid(1);
            if (na.size() != nb.size())
                return na.size() < nb.size() ? -1 : 1;
            if (const int c = na.compare(nb); c != 0)
                return c;
            i = ei;
            j = ej;
            continue;
        }
        const QChar ca = a.at(i).toCaseFolded(), cb = b.at(j).toCaseFolded();
        if (ca != cb)
            return QString(ca).localeAwareCompare(QString(cb)) < 0 ? -1 : 1;
        ++i;
        ++j;
    }
    return (a.size() - i) < (b.size() - j) ? -1 : (a.size() - i) > (b.size() - j) ? 1 : a.compare(b);
}
}

bool FileListing::isAppImageName(const QString &name) { return name.endsWith(".appimage"_L1, Qt::CaseInsensitive); }

QList<FileListing::Item> FileListing::list(const QString &folder, bool appImagesOnly, bool *readable)
{
    QList<Item> items;
    const QDir dir(folder);
    const bool ok = dir.exists() && QFileInfo(folder).isReadable() && QFileInfo(folder).isExecutable();
    if (readable)
        *readable = ok;
    if (!ok)
        return items;
    const QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::NoSort);
    for (const QFileInfo &info : entries) {
        const bool isDir = info.isDir();
        if (!isDir && !info.isFile())
            continue;                                   // dispositivos, sockets, links quebrados
        if (!isDir && appImagesOnly && !isAppImageName(info.fileName()))
            continue;
        items.append({info.fileName(), info.absoluteFilePath(), isDir, isDir ? 0 : info.size(), info.lastModified()});
    }
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        if (a.dir != b.dir)
            return a.dir;
        return naturalCompare(a.name, b.name) < 0;
    });
    return items;
}

bool FileListing::isExternalMount(const QString &mountPoint, const QString &device)
{
    return (mountPoint.startsWith("/media/"_L1) || mountPoint.startsWith("/run/media/"_L1) || mountPoint.startsWith("/mnt/"_L1))
        && device.startsWith("/dev/"_L1);
}

QList<FileListing::Place> FileListing::places(const QString &home, const QString &downloads)
{
    QList<Place> list{{tr_("Pasta pessoal"), home, u"home"_s}};
    if (!downloads.isEmpty() && downloads != home && QFileInfo(downloads).isDir())
        list.append({tr_("Downloads"), downloads, u"downloads"_s});
    list.append({tr_("Sistema de arquivos"), u"/"_s, u"root"_s});
    QList<Place> devices;
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        if (!s.isValid() || !s.isReady() || !isExternalMount(s.rootPath(), QString::fromUtf8(s.device())))
            continue;
        QString name = s.name();
        if (name.isEmpty())
            name = QFileInfo(s.rootPath()).fileName();
        devices.append({name, s.rootPath(), u"device"_s});
    }
    std::sort(devices.begin(), devices.end(), [](const Place &a, const Place &b) { return a.name.localeAwareCompare(b.name) < 0; });
    return list + devices;
}
