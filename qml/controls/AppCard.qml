// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Um aplicativo na grade: ícone, nome, resumo e os formatos logo abaixo do nome
Rectangle {
    id: card

    property string name
    property string summary
    property string icon
    property list<string> formats
    property list<string> installed
    signal clicked()

    implicitHeight: 88
    radius: Theme.menuRadius
    color: tap.pressed ? Theme.selected : (hover.hovered ? Theme.hover : Theme.fieldBg)

    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: name + ". " + summary
    Accessible.onPressAction: clicked()
    Keys.onReturnPressed: card.clicked()
    Keys.onEnterPressed: card.clicked()
    Keys.onSpacePressed: card.clicked()

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 14

        AppIcon { icon: card.icon; size: 48 }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Text {
                Layout.fillWidth: true
                text: card.name
                color: Theme.text
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Row {
                spacing: 5
                Repeater {
                    model: card.formats
                    delegate: FormatTag {
                        required property string modelData
                        format: modelData
                        installed: card.installed.indexOf(modelData) >= 0
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: card.summary
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }
    }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; onTapped: card.clicked() }
    FocusRing { shown: card.activeFocus; radius: card.radius + 3 }
}
