// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS (origem: Fine e PMedia)
#include "iconprovider.h"

#include <QIcon>

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int side = requestedSize.isValid() && requestedSize.width() > 0
                         ? requestedSize.width() : 64;

    // "nome@dark": o aplicativo está em tema escuro. Se o tema de ícones do sistema for claro
    // (Plasma claro com a PStore forçada no escuro), usa a variante escura do mesmo tema, para
    // os ícones monocromáticos não sumirem no fundo escuro. Roda na thread da interface.
    QString name = id;
    const bool dark = name.endsWith(QLatin1String("@dark"));
    if (dark)
        name.chop(5);
    QIcon icon;
    const QString theme = QIcon::themeName();
    if (dark && !theme.endsWith(QLatin1String("-dark"))) {
        QIcon::setThemeName(theme + QStringLiteral("-dark"));
        icon = QIcon::fromTheme(name);
        if (!icon.isNull())
            icon = QIcon(icon.pixmap(side, side));    // fixa a imagem antes de voltar o tema
        QIcon::setThemeName(theme);
    }
    if (icon.isNull())
        icon = QIcon::fromTheme(name);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));

    QPixmap pix = icon.pixmap(side, side);
    if (pix.isNull()) {
        // Sem ícone no tema: devolve um quadrado transparente em vez de falhar.
        pix = QPixmap(side, side);
        pix.fill(Qt::transparent);
    }
    if (size)
        *size = pix.size();
    return pix;
}
