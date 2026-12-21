// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import PStore

// Ícone de um aplicativo, carregado em segundo plano só quando aparece na tela
Image {
    property string icon
    property real size: 48
    property bool broken: false          // o arquivo sumiu (fonte removida): usa o ícone genérico

    width: size
    height: size
    asynchronous: true
    fillMode: Image.PreserveAspectFit
    sourceSize: Qt.size(Math.ceil(size * Screen.devicePixelRatio), Math.ceil(size * Screen.devicePixelRatio))
    source: App.iconUrl(broken ? "" : icon)
    onIconChanged: broken = false
    onStatusChanged: if (status === Image.Error) broken = true
    Accessible.ignored: true
}
