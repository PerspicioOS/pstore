// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Operação em andamento, na base da janela. A loja continua utilizável enquanto isso.
Item {
    id: bar

    readonly property bool active: Store.current.title !== undefined

    implicitHeight: active ? 58 : 0
    visible: active
    clip: true

    Separator { anchors.top: parent.top; width: parent.width }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 14
        spacing: 16
        ColumnLayout {
            Layout.preferredWidth: bar.width * 0.42
            Layout.maximumWidth: bar.width * 0.42
            spacing: 2
            Text {
                Layout.fillWidth: true
                text: (Store.current.title ?? "") + (Store.queued > 0 ? "  ·  " + qsTr("%1 na fila").arg(Store.queued) : "")
                color: Theme.text
                font.pixelSize: Theme.fontSmall
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                text: Store.current.status ?? ""
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
            }
        }
        GlassProgressBar {
            Layout.fillWidth: true
            value: Store.current.percent === undefined || Store.current.percent < 0 ? -1 : Store.current.percent / 100
            running: bar.active
        }
        Text {
            Layout.preferredWidth: 38
            horizontalAlignment: Text.AlignRight
            text: Store.current.percent >= 0 ? Store.current.percent + "%" : ""
            color: Theme.subtext
            font.pixelSize: Theme.fontCaption
        }
        IconButton {
            icon: "close"
            accessibleName: qsTr("Cancelar")
            available: Store.current.kind !== "source" && Store.current.cancelling !== true
            onClicked: Store.cancelCurrent()
        }
    }
}
