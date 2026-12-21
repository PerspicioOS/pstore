// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import PStore
import Perspicio.UI

// Início: sugestões que existem no catálogo, categorias e apps nativos. Sem anúncios e sem
// ordenação paga; a seleção é fixa e está no código.
Item {
    id: home

    signal appClicked(var appId)
    signal categoryClicked(int category)
    signal nativeClicked()

    EmptyState {
        anchors.fill: parent
        visible: !Store.hasCatalog
        title: Store.indexing || Store.refreshing ? qsTr("Preparando o catálogo…") : qsTr("O catálogo ainda não foi baixado")
        message: Store.indexing || Store.refreshing ? qsTr("Na primeira vez, a lista de aplicativos é baixada dos repositórios configurados.")
                                                    : qsTr("Baixe a lista de aplicativos dos repositórios configurados neste computador.")
        iconSource: "qrc:/pstore/icons/pstore.svg"
        actionText: Store.indexing || Store.refreshing ? "" : qsTr("Atualizar catálogos")
        onActionTriggered: Store.refresh(true)
    }

    AppListModel { id: picks; keys: Store.highlights() }

    PageScroll {
        id: page
        anchors.fill: parent
        visible: Store.hasCatalog

        SectionTitle { visible: picks.total > 0; text: qsTr("Sugestões") }
        Grid {
            id: grid
            width: parent.width
            columns: Math.max(1, Math.floor((page.width - 24) / 290))
            columnSpacing: 12
            rowSpacing: 12
            Repeater {
                model: picks
                delegate: AppCard {
                    id: pick
                    required property var model
                    required property int index
                    visible: index < 6
                    width: (grid.width - grid.columnSpacing * (grid.columns - 1)) / grid.columns
                    name: pick.model.name
                    summary: pick.model.summary
                    icon: pick.model.icon
                    formats: pick.model.formats
                    installed: pick.model.installed
                    onClicked: home.appClicked(pick.model.appId)
                }
            }
        }

        SectionTitle { text: qsTr("Categorias") }
        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: Store.categories
                delegate: ChoicePill {
                    required property var modelData
                    text: modelData.name
                    glyph: modelData.icon
                    onClicked: home.categoryClicked(modelData.id)
                }
            }
        }

        SectionTitle { text: qsTr("Apps nativos do Perspicio OS") }
        Flow {
            width: parent.width
            spacing: 6
            Repeater {
                model: { Store.revision; return Store.nativeApps() }
                delegate: Item {
                    id: nativeApp
                    required property var modelData
                    width: 84
                    height: 88
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Keys.onReturnPressed: home.nativeClicked()
                    Keys.onSpacePressed: home.nativeClicked()
                    Rectangle { anchors.fill: parent; radius: Theme.menuRadius; color: hover.hovered ? Theme.hover : "transparent" }
                    AppIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 10
                        size: 48
                        icon: "qrc:/pstore/icons/native/" + nativeApp.modelData.package + ".svg"
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 8
                        text: nativeApp.modelData.name
                        color: Theme.text
                        font.pixelSize: Theme.fontCaption
                    }
                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: home.nativeClicked() }
                    FocusRing { shown: nativeApp.activeFocus; radius: Theme.menuRadius + 3 }
                }
            }
        }
    }
}
