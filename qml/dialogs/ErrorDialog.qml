// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Perspicio.UI

// Erro em linguagem simples; a mensagem técnica fica recolhida
GlassDialog {
    id: dialog

    property string title
    property string message
    property string details
    property bool expanded: false

    function show(t, m, d) {
        title = t
        message = m
        details = d ?? ""
        expanded = false
        open()
    }

    width: 440

    contentItem: ColumnLayout {
        spacing: 12
        Text { Layout.fillWidth: true; text: dialog.title; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        Text { Layout.fillWidth: true; text: dialog.message; color: Theme.subtext; font.pixelSize: Theme.fontBody; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(160, technical.implicitHeight)
            visible: dialog.expanded
            contentHeight: technical.implicitHeight
            clip: true
            ScrollBar.vertical: ScrollBar {}
            TextEdit {
                id: technical
                width: parent.width - 10
                readOnly: true
                selectByMouse: true
                text: dialog.details
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.WrapAnywhere
                textFormat: TextEdit.PlainText
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            PillButton { visible: dialog.details !== "" && !dialog.expanded; text: qsTr("Detalhes técnicos"); onClicked: dialog.expanded = true }
            Item { Layout.fillWidth: true }
            PillButton { text: qsTr("Fechar"); primary: true; onClicked: dialog.close() }
        }
    }
}
