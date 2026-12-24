// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Etiqueta do formato: DEB, Flatpak ou AppImage
Rectangle {
    id: tag

    property string format
    property bool installed: false

    implicitWidth: label.implicitWidth + 14
    implicitHeight: 20
    radius: 10
    color: installed ? Theme.selected : Theme.fieldBg
    Accessible.role: Accessible.StaticText
    Accessible.name: label.text + (installed ? ", " + qsTr("instalado") : "")

    Text {
        id: label
        anchors.centerIn: parent
        text: (tag.installed ? "✓ " : "") + (tag.format === "deb" ? "DEB" : tag.format === "flatpak" ? "Flatpak" : tag.format === "appimage" ? "AppImage" : tag.format)
        color: tag.installed ? Theme.text : Theme.subtext
        font.pixelSize: 11
        font.weight: Font.DemiBold
    }
}
