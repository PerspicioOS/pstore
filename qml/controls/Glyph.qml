// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Ícone de traço na cor do tema (veja src/app/glyphprovider.cpp)
Image {
    id: glyph

    property string name
    property color color: Theme.text
    property real size: 20

    width: size
    height: size
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio), Math.ceil(size * Screen.devicePixelRatio))
    source: name === "" ? "" : "image://glyph/" + name + "/" + color.toString().slice(-6)
}
