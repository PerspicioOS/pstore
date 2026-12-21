// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import PStore
import Perspicio.UI

// Grade de aplicativos: só os cartões visíveis existem na memória
GridView {
    id: grid

    signal appClicked(var appId)
    readonly property int columns: Math.max(1, Math.floor(width / 290))

    clip: true
    leftMargin: 18
    rightMargin: 6
    topMargin: 4
    bottomMargin: 18
    cellWidth: Math.floor((width - leftMargin - rightMargin) / columns)
    cellHeight: 100
    cacheBuffer: 200
    reuseItems: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    delegate: Item {
        id: cell
        required property var model
        width: grid.cellWidth
        height: grid.cellHeight
        AppCard {
            anchors.fill: parent
            anchors.rightMargin: 12
            anchors.bottomMargin: 12
            name: cell.model.name
            summary: cell.model.summary
            icon: cell.model.icon
            formats: cell.model.formats
            installed: cell.model.installed
            onClicked: grid.appClicked(cell.model.appId)
        }
    }
}
