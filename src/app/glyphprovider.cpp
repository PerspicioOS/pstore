// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "glyphprovider.h"

#include <QBuffer>
#include <QHash>
#include <QImageReader>

using namespace Qt::StringLiterals;

namespace {
struct Glyph { const char *stroke; const char *fill = ""; };

const QHash<QString, Glyph> &glyphs()
{
    static const QHash<QString, Glyph> table = {
        {u"home"_s, {"M4 11.2L12 4.5l8 6.7 M6 9.8V19h12V9.8 M10 19v-5h4v5"}},
        {u"explore"_s, {"M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 1 0 0-17z M15.4 8.6l-2 4.8-4.8 2 2-4.8z"}},
        {u"native"_s, {"M12 3.8l7.4 4.2v8L12 20.2 4.6 16V8z M4.8 8.1L12 12.2l7.2-4.1 M12 12.2V20"}},
        {u"installed"_s, {"M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 1 0 0-17z M8 12.3l2.8 2.8 5.2-5.6"}},
        {u"appimage"_s, {"M6.5 3.5h7.5l4 4v13h-11.5z M14 3.5v4h4 M12.2 10.5v6 M9.6 14l2.6 2.6 2.6-2.6"}},
        {u"update"_s, {"M19.5 12a7.5 7.5 0 0 1-13.4 4.6 M4.5 12a7.5 7.5 0 0 1 13.4-4.6 M18.4 3.8v3.9h-3.9 M5.6 20.2v-3.9h3.9"}},
        {u"back"_s, {"M15 5l-7 7 7 7"}},
        {u"up"_s, {"M12 19V5.5 M6 11.5l6-6 6 6"}},
        {u"download"_s, {"M12 4v11 M7.5 10.5L12 15l4.5-4.5 M5 19.5h14"}},
        {u"drive"_s, {"M5.5 5.5h13l1.5 8v5H4v-5z M4 13.5h16 M16.5 16.2h.4"}},
        {u"computer"_s, {"M4 5h16v11H4z M9.5 20h5 M12 16v4"}},
        {u"more"_s, {"", "M5 10.2a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0-3.6z M12 10.2a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0-3.6z M19 10.2a1.8 1.8 0 1 0 0 3.6a1.8 1.8 0 1 0 0-3.6z"}},
        {u"close"_s, {"M6 6l12 12 M18 6L6 18"}},
        {u"check"_s, {"M5 12.5l4.5 4.5L19 7.5"}},
        {u"trash"_s, {"M5 7h14 M9.5 7V4.5h5V7 M7 7l1 13h8l1-13"}},
        {u"folder"_s, {"M3.5 7a1.5 1.5 0 0 1 1.5-1.5h4.5l2 2H19a1.5 1.5 0 0 1 1.5 1.5v8A1.5 1.5 0 0 1 19 18.5H5A1.5 1.5 0 0 1 3.5 17z"}},
        {u"info"_s, {"M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 1 0 0-17z M12 11v5.5 M12 7.8v.4"}},
        {u"adjust"_s, {"M4 7h9 M17 7h3 M4 17h3 M11 17h9 M15 4.5v5 M9 14.5v5"}},
        {u"sources"_s, {"M12 4c4.4 0 7.5 1.2 7.5 2.8S16.4 9.6 12 9.6 4.5 8.4 4.5 6.8 7.6 4 12 4z M4.5 6.8v10.4c0 1.6 3.1 2.8 7.5 2.8s7.5-1.2 7.5-2.8V6.8 M4.5 12c0 1.6 3.1 2.8 7.5 2.8s7.5-1.2 7.5-2.8"}},
        {u"theme"_s, {"M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 1 0 0-17z", "M12 3.5a8.5 8.5 0 0 1 0 17z"}},
        {u"play"_s, {"", "M8 5.2v13.6l11-6.8z"}},
        {u"image"_s, {"M4 5.5h16v13H4z M4.5 16l4.5-4.5 3.5 3.5 2.5-2.5 4.5 4.5 M15.2 9.2h.4"}},
        {u"globe"_s, {"M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 1 0 0-17z M3.8 12h16.4 M12 3.5c2.6 2.4 3.8 5.2 3.8 8.5s-1.2 6.1-3.8 8.5c-2.6-2.4-3.8-5.2-3.8-8.5s1.2-6.1 3.8-8.5z"}},
        {u"document"_s, {"M6.5 3.5h7.5l4 4v13h-11.5z M14 3.5v4h4 M9.5 12h5.5 M9.5 15.5h5.5"}},
        {u"game"_s, {"M8 7.5h8a5 5 0 0 1 4.8 6.4l-.6 2.2a2.2 2.2 0 0 1-3.8.8L14.6 15H9.4l-1.8 1.9a2.2 2.2 0 0 1-3.8-.8l-.6-2.2A5 5 0 0 1 8 7.5z M8.2 9.8v3 M6.7 11.3h3 M15.8 11.3h.4"}},
        {u"education"_s, {"M12 5L2.8 9.5 12 14l9.2-4.5z M6.5 11.6v4.6c1.4 1.4 3.3 2 5.5 2s4.1-.6 5.5-2v-4.6"}},
        {u"science"_s, {"M9.5 3.5h5 M10.5 3.5v6L5 18.2a1.6 1.6 0 0 0 1.4 2.3h11.2a1.6 1.6 0 0 0 1.4-2.3L13.5 9.5v-6 M7.6 14.5h8.8"}},
        {u"code"_s, {"M8.5 7L3.5 12l5 5 M15.5 7l5 5-5 5 M13.5 5l-3 14"}},
        {u"tools"_s, {"M14.5 4.2a4.6 4.6 0 0 0-3.9 6.4L4.2 17a1.9 1.9 0 0 0 2.8 2.8l6.4-6.4a4.6 4.6 0 0 0 6.4-3.9 4.6 4.6 0 0 0-.4-2.4L16.6 10 14 7.4l2.9-2.8a4.6 4.6 0 0 0-2.4-.4z"}},
    };
    return table;
}
}

QImage GlyphProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const Glyph g = glyphs().value(id.section(u'/', 0, 0), {"M6 6h12v12H6z"});
    const QByteArray color = '#' + id.section(u'/', 1, 1).toLatin1().left(6);
    QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>";
    if (*g.fill)
        svg += "<path d='" + QByteArray(g.fill) + "' fill='" + color + "'/>";
    if (*g.stroke)
        svg += "<path d='" + QByteArray(g.stroke) + "' fill='none' stroke='" + color
             + "' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'/>";
    svg += "</svg>";
    QBuffer buffer;
    buffer.setData(svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    const int side = requestedSize.width() > 0 ? requestedSize.width() : 24;
    reader.setScaledSize({side, side});
    const QImage image = reader.read();
    if (size)
        *size = image.size();
    return image;
}
