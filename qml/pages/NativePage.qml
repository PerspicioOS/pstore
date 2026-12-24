// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import PStore
import Perspicio.UI

// Aplicativos do Perspicio OS: lista do catálogo local (src/core/nativecatalog), estado e versões
// do gerenciador de pacotes
PageScroll {
    id: page

    signal appClicked(var id)

    // Só aparece quando o repositório do Perspicio OS não pode ser usado agora
    Text {
        width: parent.width
        bottomPadding: 4
        visible: text !== ""
        text: Store.nativeRepo === "absent"
              ? qsTr("O repositório do Perspicio OS não está entre as fontes deste computador. A PStore mostra o que está instalado; instalar e atualizar por aqui depende dele.")
            : Store.nativeRepo === "empty"
              ? qsTr("O repositório do Perspicio OS está configurado, mas a lista de aplicativos dele ainda não foi baixada ou não pôde ser obtida. Verifique a conexão e atualize os catálogos.")
            : Store.nativeRepo === "error"
              ? qsTr("Não foi possível consultar o repositório do Perspicio OS. %1").arg(Store.nativeRepoError)
            : ""
        color: Theme.subtext
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    ActionButton {
        visible: Store.nativeRepo === "empty" || Store.nativeRepo === "error"
        text: Store.refreshing ? qsTr("Atualizando…") : qsTr("Atualizar catálogos")
        available: !Store.refreshing && Store.current.title === undefined
        onClicked: Store.refresh(true)
    }
    Repeater {
        model: { Store.revision; Store.nativeRevision; return Store.nativeApps() }
        delegate: ListRow {
            id: row
            required property var modelData
            readonly property var app: row.modelData
            readonly property bool busy: { Store.current; Store.queued; return Store.isBusyWith("deb", app.ref) || Store.isBusyWith("deb", app.package) }
            readonly property bool canUpdate: app.updateId !== "" || app.replaces
            // Ficha técnica: a mesma dos aplicativos DEB e Flatpak
            readonly property var appId: { Store.revision; return Store.appIdForNative(app.package) }
            width: page.width - 36
            clickable: appId > 0
            onClicked: page.appClicked(appId)
            icon: app.icon
            title: app.name
            subtitle: app.description
            Text {
                text: row.busy ? qsTr("Em andamento…")
                    : row.canUpdate ? qsTr("%1 · %2 → %3").arg(row.app.originLabel).arg(row.app.installedVersion).arg(row.app.availableVersion)
                    : row.app.installed ? qsTr("Instalado · %1").arg(row.app.installedVersion)
                    : row.app.available ? qsTr("%1 · %2").arg(row.app.originLabel).arg(row.app.availableVersion)
                    : qsTr("Não instalado")
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
            }
            ActionButton {
                visible: row.canUpdate
                primary: true
                text: qsTr("Atualizar")
                available: !row.busy && !Store.preparing
                onClicked: Store.prepareNativeUpdate(row.app)
            }
            ActionButton {
                visible: row.app.installed && row.app.package !== "pstore"
                text: qsTr("Abrir")
                onClicked: Store.launch(row.app.name, row.app)
            }
            ActionButton {
                visible: row.app.installed && row.app.package !== "pstore"
                text: qsTr("Remover")
                available: !row.busy && !Store.preparing
                onClicked: Store.prepareRemove(row.app.name, row.app)
            }
            ActionButton {
                visible: !row.app.installed && row.app.available
                primary: true
                text: qsTr("Instalar")
                available: !row.busy && !Store.preparing
                onClicked: Store.prepareInstall(row.app.name, row.app)
            }
        }
    }
}
