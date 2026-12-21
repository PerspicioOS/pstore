// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Opção de um grupo (formato, categoria, filtro). A escolhida fica na cor de seleção do tema.
Rectangle {
    id: pill

    property string text
    property string glyph
    property bool checked: false
    signal clicked()

    implicitWidth: row.implicitWidth + 26
    implicitHeight: 32
    radius: 16
    color: checked ? Theme.selected : (hover.hovered ? Theme.hover : Theme.fieldBg)
    border.width: checked ? 1 : 0
    border.color: Theme.accent

    activeFocusOnTab: true
    Accessible.role: Accessible.RadioButton
    Accessible.name: text
    Accessible.checked: checked
    Accessible.onPressAction: clicked()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            pill.clicked()
            event.accepted = true
        }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Glyph { visible: pill.glyph !== ""; anchors.verticalCenter: parent.verticalCenter; size: 16; name: pill.glyph }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: pill.text
            color: Theme.text
            font.pixelSize: Theme.fontSmall
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: pill.clicked() }
    FocusRing { shown: pill.activeFocus; radius: pill.radius + 3 }
}
