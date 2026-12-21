// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
// Mesmo desenho do IconButton do Audire e do ToolbarButton da Perspicio UI (34 × 34, raio 10).
import QtQuick
import Perspicio.UI

Rectangle {
    id: btn

    property string icon
    property string accessibleName
    property color iconColor: Theme.text
    property bool available: true        // separado de enabled, que também cai com um diálogo aberto
    signal clicked()

    implicitWidth: Theme.toolbarButtonSize
    implicitHeight: Theme.toolbarButtonSize
    radius: Theme.itemRadius
    enabled: available
    opacity: available ? 1.0 : Theme.opacityDisabledButton
    color: tap.pressed ? Theme.selected : (hover.hovered ? Theme.hover : "transparent")

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: accessibleName
    Accessible.onPressAction: if (enabled) clicked()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            btn.clicked()
            event.accepted = true
        }
    }

    Glyph { anchors.centerIn: parent; name: btn.icon; color: btn.iconColor }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; onTapped: btn.clicked() }
    FocusRing { shown: btn.activeFocus; radius: btn.radius + 3 }
}
