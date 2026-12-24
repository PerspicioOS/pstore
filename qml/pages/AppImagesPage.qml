// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// AppImages locais. Nada aqui pesquisa ou baixa pela internet.
Item {
    id: page

    signal importRequested()
    signal appClicked(var id)
    signal replaceRequested(string id)
    signal removeRequested(var item)

    EmptyState {
        anchors.fill: parent
        visible: AppImages.items.length === 0 && !AppImages.busy
        title: qsTr("Nenhum AppImage importado")
        message: qsTr("Arraste um arquivo AppImage para esta janela ou escolha um no computador. O original é preservado, e o aplicativo passa a aparecer no menu do sistema.")
        actionText: qsTr("Importar AppImage")
        onActionTriggered: page.importRequested()
    }

    PageScroll {
        id: scroll
        anchors.fill: parent
        visible: AppImages.items.length > 0 || AppImages.busy

        RowLayout {
            width: parent.width
            spacing: 8
            Text {
                Layout.fillWidth: true
                text: qsTr("Arquivos em %1").arg(App.displayPath(AppImages.folder))
                color: Theme.subtext
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
            PillButton { text: qsTr("Abrir a pasta"); onClicked: AppImages.showFolder() }
            ActionButton { text: qsTr("Importar"); primary: true; available: !AppImages.busy; onClicked: page.importRequested() }
        }
        Text {
            width: parent.width
            visible: !AppImages.toolsAvailable
            text: qsTr("Instale o pacote squashfs-tools para a PStore ler o nome, o ícone e a versão dos AppImages.")
            color: Theme.danger
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
        }
        Rectangle {
            width: parent.width
            height: 56
            visible: AppImages.busy
            radius: Theme.menuRadius
            color: Theme.fieldBg
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 12
                spacing: 14
                Text { text: AppImages.busyText; color: Theme.text; font.pixelSize: Theme.fontSmall; elide: Text.ElideMiddle; Layout.maximumWidth: scroll.width * 0.4 }
                GlassProgressBar { Layout.fillWidth: true; value: AppImages.percent < 0 ? -1 : AppImages.percent / 100; running: AppImages.busy }
                IconButton { visible: AppImages.percent >= 0; icon: "close"; accessibleName: qsTr("Cancelar"); onClicked: AppImages.cancel() }
            }
        }
        Repeater {
            model: AppImages.items
            delegate: ListRow {
                id: row
                required property var modelData
                readonly property var appId: { Store.revision; return Store.appIdForAppImage(row.modelData.id) }
                width: scroll.width - 36
                clickable: appId > 0
                onClicked: page.appClicked(appId)
                icon: row.modelData.icon
                title: row.modelData.name
                subtitle: row.modelData.missing ? qsTr("O arquivo não está mais na pasta")
                        : [row.modelData.version ? qsTr("Versão %1").arg(row.modelData.version) : "", App.formatSize(row.modelData.size),
                           row.modelData.trusted ? "" : qsTr("ainda não foi aberto")].filter(t => t !== "").join("  ·  ")
                PillButton { text: qsTr("Abrir"); visible: !row.modelData.missing; onClicked: AppImages.run(row.modelData.id) }
                ActionButton { text: qsTr("Substituir…"); available: !AppImages.busy; onClicked: page.replaceRequested(row.modelData.id) }
                IconButton { icon: "trash"; accessibleName: qsTr("Remover %1").arg(row.modelData.name); onClicked: page.removeRequested(row.modelData) }
            }
        }
    }
}
