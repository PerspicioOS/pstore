// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

Item {
    id: page

    signal appClicked(var appId)

    Component.onCompleted: if (!Store.updatesChecked && !Store.checkingUpdates) Store.checkUpdates()

    function subtitle(u) {
        if (u.system) return (u.security ? qsTr("Inclui correções de segurança. ") : "") + u.components.join(", ")
        const change = u.to ? (u.from ? u.from + "  →  " + u.to : u.to) : u.from ? qsTr("Atualização disponível · instalada: %1").arg(u.from) : qsTr("Atualização disponível")
        return (u.security ? qsTr("Correção de segurança · ") : "") + change
    }

    EmptyState {
        anchors.fill: parent
        visible: Store.updates.length === 0
        title: Store.checkingUpdates || !Store.updatesChecked ? qsTr("Verificando atualizações…")
             : Store.updatesError !== "" ? qsTr("Não foi possível verificar tudo") : qsTr("Tudo atualizado")
        message: Store.checkingUpdates || !Store.updatesChecked ? ""
               : Store.updatesError !== "" ? Store.updatesError
               : Settings.lastRefresh.getTime() > 0 ? qsTr("Catálogos atualizados em %1.").arg(Settings.lastRefresh.toLocaleString(Qt.locale(), Locale.ShortFormat))
                                                   : qsTr("Segundo os catálogos que já estão neste computador.")
        actionText: Store.checkingUpdates || Store.refreshing ? "" : qsTr("Procurar atualizações")
        onActionTriggered: Store.refresh(true)
    }

    PageScroll {
        id: scroll
        anchors.fill: parent
        visible: Store.updates.length > 0
        RowLayout {
            width: parent.width
            spacing: 8
            Text {
                Layout.fillWidth: true
                text: Store.refreshing || Store.checkingUpdates ? qsTr("Verificando…") : (Store.updateCount === 0 ? qsTr("Aplicativos atualizados") : Store.updateCount === 1 ? qsTr("1 atualização disponível") : qsTr("%1 atualizações disponíveis").arg(Store.updateCount))
                color: Theme.subtext
                font.pixelSize: Theme.fontSmall
            }
            ActionButton { text: qsTr("Verificar de novo"); available: !Store.refreshing; onClicked: Store.refresh(true) }
            ActionButton { text: qsTr("Atualizar tudo"); primary: true; visible: Store.updateCount > 0; available: !Store.preparing; onClicked: Store.prepareUpdate(Store.updates) }
        }
        Text {
            width: parent.width
            visible: Store.updatesError !== ""
            text: Store.updatesError
            color: Theme.danger
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
        }
        Repeater {
            model: Store.updates
            delegate: ListRow {
                id: row
                required property var modelData
                readonly property bool busy: { Store.current; Store.queued; return Store.isBusyWith(modelData.format, modelData.format === "deb" ? modelData.ids[0].split(";")[0] : modelData.ids[0]) }
                width: scroll.width - 36
                icon: row.modelData.icon
                title: row.modelData.name
                tag: row.modelData.format
                subtitle: page.subtitle(row.modelData)
                clickable: !row.modelData.system && row.modelData.appId !== undefined
                onClicked: page.appClicked(row.modelData.appId)
                ActionButton {
                    text: row.modelData.external ? qsTr("Abrir no PConfig") : row.busy ? qsTr("Em andamento…") : qsTr("Atualizar")
                    available: row.modelData.external === true || (!row.busy && !Store.preparing)
                    onClicked: row.modelData.external ? Store.openSystemUpdates() : Store.prepareUpdate([row.modelData])
                }
            }
        }
    }
}
