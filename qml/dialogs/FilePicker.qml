// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Seletor de arquivos da PStore, no visual da Perspicio UI (claro e escuro). Só escolhe um
// arquivo: não abre, não executa e não altera nada.
GlassDialog {
    id: dialog

    property string title
    property string acceptText: qsTr("Escolher")
    property string selectedPath
    signal fileChosen(string path)

    // Abre na última pasta usada; na primeira vez, na pasta inicial indicada
    function openAt(folder) {
        browser.reloadPlaces()
        if (browser.folder === "") browser.folder = folder
        else browser.reload()
        selectedPath = ""
        open()
        list.forceActiveFocus()
    }
    function openEntry(entry) {
        if (entry.dir) {
            browser.folder = entry.path
            selectedPath = ""
            list.currentIndex = -1
        } else {
            choose(entry.path)
        }
    }
    function choose(path) {
        if (path === "") return
        close()
        fileChosen(path)
    }

    width: Math.min(parent ? parent.width - 48 : 760, 760)
    height: Math.min(parent ? parent.height - 48 : 520, 520)

    FileBrowser { id: browser }

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            Layout.fillWidth: true
            text: dialog.title
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
        }

        RowLayout {
            Layout.fillHeight: true
            Layout.fillWidth: true
            spacing: 12

            // Locais
            ListView {
                id: placesList
                Layout.preferredWidth: 180
                Layout.fillHeight: true
                clip: true
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                model: browser.places
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Locais")
                delegate: Rectangle {
                    id: place
                    required property var modelData
                    readonly property bool current: browser.folder === place.modelData.path
                    width: placesList.width
                    height: Theme.sidebarItemHeight
                    radius: Theme.itemRadius
                    color: current ? Theme.selected : placeHover.hovered ? Theme.hover : "transparent"
                    Accessible.role: Accessible.ListItem
                    Accessible.name: place.modelData.name
                    Accessible.selected: current
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 10
                        Glyph {
                            size: 18
                            name: ({ home: "home", downloads: "download", root: "computer", device: "drive" })[place.modelData.kind] ?? "folder"
                        }
                        Text {
                            Layout.fillWidth: true
                            text: place.modelData.name
                            color: Theme.text
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                        }
                    }
                    HoverHandler { id: placeHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: dialog.openEntry({ dir: true, path: place.modelData.path }) }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    IconButton {
                        icon: "up"
                        accessibleName: qsTr("Pasta acima")
                        available: browser.canGoUp
                        onClicked: { browser.up(); dialog.selectedPath = "" }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: browser.displayFolder
                        color: Theme.subtext
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideMiddle
                        textFormat: Text.PlainText
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.menuRadius
                    color: Theme.fieldBg

                    ListView {
                        id: list
                        anchors.fill: parent
                        anchors.margins: 6
                        clip: true
                        spacing: 1
                        currentIndex: -1
                        boundsBehavior: Flickable.StopAtBounds
                        keyNavigationEnabled: true
                        activeFocusOnTab: true
                        model: browser.entries
                        // Pasta nova: nada escolhido até o usuário escolher
                        onModelChanged: currentIndex = -1
                        ScrollBar.vertical: ScrollBar {}
                        Accessible.role: Accessible.List
                        Accessible.name: qsTr("Arquivos de %1").arg(browser.displayFolder)
                        onCurrentIndexChanged: {
                            const e = browser.entries[currentIndex]
                            dialog.selectedPath = e && !e.dir ? e.path : ""
                        }
                        Keys.onPressed: event => {
                            const e = browser.entries[list.currentIndex]
                            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && e) {
                                dialog.openEntry(e)
                                event.accepted = true
                            } else if (event.key === Qt.Key_Backspace || (event.key === Qt.Key_Up && (event.modifiers & Qt.AltModifier))) {
                                browser.up()
                                event.accepted = true
                            }
                        }
                        delegate: Rectangle {
                            id: entry
                            required property var modelData
                            required property int index
                            width: list.width - 8
                            height: 36
                            radius: Theme.menuItemRadius
                            color: list.currentIndex === entry.index ? Theme.selected : entryHover.hovered ? Theme.hover : "transparent"
                            Accessible.role: Accessible.ListItem
                            Accessible.name: entry.modelData.dir ? qsTr("Pasta %1").arg(entry.modelData.name) : entry.modelData.name
                            Accessible.selected: list.currentIndex === entry.index
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 12
                                spacing: 10
                                Glyph {
                                    size: 18
                                    name: entry.modelData.dir ? "folder" : entry.modelData.name.toLowerCase().endsWith(".appimage") ? "appimage" : "document"
                                    color: entry.modelData.dir ? Theme.folderBottom : Theme.text
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: entry.modelData.name
                                    color: Theme.text
                                    font.pixelSize: Theme.fontSmall
                                    elide: Text.ElideMiddle
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    visible: !entry.modelData.dir
                                    text: App.formatSize(entry.modelData.size)
                                    color: Theme.subtext
                                    font.pixelSize: Theme.fontCaption
                                }
                            }
                            HoverHandler { id: entryHover }
                            TapHandler {
                                onTapped: { list.currentIndex = entry.index; list.forceActiveFocus() }
                                onDoubleTapped: dialog.openEntry(entry.modelData)
                            }
                        }
                    }
                    FocusRing { shown: list.activeFocus && list.currentIndex < 0; radius: Theme.menuRadius + 3 }

                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 48
                        visible: list.count === 0
                        horizontalAlignment: Text.AlignHCenter
                        text: !browser.readable ? qsTr("Você não tem permissão para abrir esta pasta.")
                            : browser.appImagesOnly ? qsTr("Nenhum AppImage nesta pasta.")
                            : qsTr("Esta pasta está vazia.")
                        color: Theme.subtext
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ChoicePill { text: qsTr("Só AppImages"); checked: browser.appImagesOnly; onClicked: browser.appImagesOnly = true }
            ChoicePill { text: qsTr("Todos os arquivos"); checked: !browser.appImagesOnly; onClicked: browser.appImagesOnly = false }
            Item { Layout.fillWidth: true }
            PillButton { text: qsTr("Cancelar"); onClicked: dialog.close() }
            ActionButton {
                primary: true
                text: dialog.acceptText
                available: dialog.selectedPath !== ""
                onClicked: dialog.choose(dialog.selectedPath)
            }
        }
    }
}
