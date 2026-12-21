// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Confirmação de uma mudança no sistema, com tudo o que ela traz junto
GlassDialog {
    id: dialog

    property var request: ({})
    property bool accepted: false

    function openWith(r) { request = r; accepted = false; open() }

    width: 460
    onClosed: if (!accepted) Store.dismiss()

    contentItem: ColumnLayout {
        spacing: 12
        Text {
            Layout.fillWidth: true
            text: dialog.request.title ?? ""
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
        }
        Text {
            Layout.fillWidth: true
            text: dialog.request.message ?? ""
            color: Theme.subtext
            font.pixelSize: Theme.fontBody
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
        }
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(240, groups.implicitHeight)
            visible: (dialog.request.items ?? []).length > 0
            contentHeight: groups.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Column {
                id: groups
                width: parent.width - 10
                spacing: 8
                Repeater {
                    model: dialog.request.items ?? []
                    delegate: Column {
                        id: group
                        required property var modelData
                        width: groups.width
                        spacing: 2
                        Text { width: parent.width; text: group.modelData.title; color: Theme.text; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold; wrapMode: Text.Wrap }
                        Text { width: parent.width; text: group.modelData.names.join(", "); color: Theme.subtext; font.pixelSize: Theme.fontCaption; wrapMode: Text.Wrap; textFormat: Text.PlainText }
                    }
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 6
            spacing: 8
            PillButton { text: qsTr("Cancelar"); onClicked: dialog.close() }
            PillButton {
                text: dialog.request.confirmText ?? ""
                primary: true
                danger: dialog.request.danger === true
                onClicked: { dialog.accepted = true; dialog.close(); Store.confirm() }
            }
        }
    }
}
