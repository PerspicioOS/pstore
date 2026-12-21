// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QQuickImageProvider>

// Ícones de traço da PStore (mesma linguagem do MediaIcon do PMedia: grade de 24 × 24, traço
// arredondado de 1,8), na cor do tema: "image://glyph/nome/RRGGBB". Independem do tema de
// ícones instalado e servem tanto aos botões quanto à barra lateral da Perspicio UI.
class GlyphProvider : public QQuickImageProvider
{
public:
    GlyphProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
