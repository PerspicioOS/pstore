// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import PStore
import Perspicio.UI

// Aplicativos do Perspicio OS, de um catálogo local (data/native.json)
PageScroll {
    id: page

    Text {
        width: parent.width
        bottomPadding: 4
        text: qsTr("Os aplicativos do Perspicio OS ainda não têm um repositório próprio. A PStore mostra o que está instalado; a instalação por aqui será liberada quando o repositório oficial estiver entre as fontes.")
        color: Theme.subtext
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    Repeater {
        model: { Store.revision; return Store.nativeApps() }
        delegate: ListRow {
            id: row
            required property var modelData
            width: page.width - 36
            icon: "qrc:/pstore/icons/native/" + row.modelData.package + ".svg"
            title: row.modelData.name
            subtitle: row.modelData.description
            Text {
                text: row.modelData.installed ? qsTr("Instalado · %1").arg(row.modelData.installedVersion)
                    : row.modelData.available ? qsTr("Disponível") : qsTr("Não instalado")
                color: Theme.subtext
                font.pixelSize: Theme.fontCaption
            }
            PillButton {
                visible: row.modelData.installed && row.modelData.package !== "pstore"
                text: qsTr("Abrir")
                onClicked: Store.launch(row.modelData.name, row.modelData)
            }
            PillButton {
                visible: !row.modelData.installed && row.modelData.available
                primary: true
                text: qsTr("Instalar")
                onClicked: Store.prepareInstall(row.modelData.name, row.modelData)
            }
        }
    }
}
