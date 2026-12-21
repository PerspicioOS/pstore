// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Explorar, resultados da pesquisa e instalados: a mesma grade com filtros diferentes
Item {
    id: browse

    property string mode: "explore"          // explore, search, installed
    property string search
    property int category: 0
    signal appClicked(var appId)

    AppListModel {
        id: apps
        search: browse.mode === "search" ? browse.search : ""
        category: browse.mode === "explore" ? browse.category : 0
        installedOnly: browse.mode === "installed"
        format: filter.format
        onQueryChanged: grid.contentY = -grid.topMargin
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 2
            spacing: 8
            visible: browse.mode === "explore"
            ChoicePill { text: qsTr("Todas"); checked: browse.category === 0; onClicked: browse.category = 0 }
            Repeater {
                model: Store.categories
                delegate: ChoicePill {
                    required property var modelData
                    text: modelData.name
                    checked: browse.category === modelData.id
                    onClicked: browse.category = modelData.id
                }
            }
        }
        RowLayout {
            id: filter
            property string format
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.bottomMargin: 4
            spacing: 8
            Text {
                Layout.fillWidth: true
                text: browse.mode === "search" ? (apps.total === 1 ? qsTr("1 resultado para «%1»") : qsTr("%1 resultados para «%2»").arg(apps.total)).arg(browse.search)
                                               : (apps.total === 1 ? qsTr("1 aplicativo") : qsTr("%1 aplicativos").arg(apps.total.toLocaleString(Qt.locale(), "f", 0)))
                color: Theme.subtext
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            ChoicePill { text: qsTr("Todos os formatos"); checked: filter.format === ""; onClicked: filter.format = "" }
            ChoicePill { text: "DEB"; checked: filter.format === "deb"; onClicked: filter.format = "deb" }
            ChoicePill { text: "Flatpak"; checked: filter.format === "flatpak"; onClicked: filter.format = "flatpak" }
        }
        AppGrid {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: apps
            onAppClicked: appId => browse.appClicked(appId)

            EmptyState {
                anchors.fill: parent
                visible: apps.total === 0
                title: browse.mode === "search" ? qsTr("Nenhum aplicativo encontrado") : qsTr("Nada por aqui")
                message: browse.mode === "search"
                    ? qsTr("Confira a escrita ou tente outra palavra. A pesquisa cobre só as fontes configuradas neste computador.")
                    : filter.format === "flatpak" && !Store.hasFlathub ? qsTr("Nenhuma fonte Flatpak oferece aplicativos. Veja «Fontes de aplicativos» no menu ⋯.")
                                                                      : qsTr("Nenhum aplicativo com esses filtros.")
            }
        }
    }
}
