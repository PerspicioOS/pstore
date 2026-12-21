// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Linha de lista (atualizações, AppImages, apps nativos): ícone, nome, detalhe e ações à direita
Rectangle {
    id: row

    property string icon
    property string title
    property string subtitle
    property string tag
    property bool clickable: false
    default property alias actions: area.data
    signal clicked()

    implicitHeight: 68
    radius: Theme.menuRadius
    color: clickable && hover.hovered ? Theme.hover : Theme.fieldBg

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 14
        AppIcon { icon: row.icon; size: 40 }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            RowLayout {
                spacing: 8
                Text {
                    Layout.maximumWidth: row.width * 0.5
                    text: row.title
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
                FormatTag { visible: row.tag !== ""; format: row.tag }
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: row.subtitle
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
        }
        RowLayout { id: area; spacing: 8 }
    }
    // Só a parte sem botões abre o item: clicar em "Atualizar" não pode mudar de página
    Item {
        anchors.fill: parent
        anchors.rightMargin: area.width + 22
        HoverHandler { id: hover; enabled: row.clickable; cursorShape: Qt.PointingHandCursor }
        TapHandler { enabled: row.clickable; onTapped: row.clicked() }
    }
}
