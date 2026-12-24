// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Um aplicativo: escolha do formato, informações daquele formato e ações
Item {
    id: page

    property var appId: 0
    signal replaceAppImage(string id)
    signal removeAppImage(var item)
    property var app: ({})
    property int offerIndex: 0
    property var info: ({})
    property string expandedShot
    readonly property var offers: app.offers ?? []
    readonly property var offer: offers[offerIndex] ?? ({})
    readonly property bool busy: { Store.current; Store.queued; return offer.ref !== undefined && Store.isBusyWith(offer.format, offer.ref) }
    readonly property bool several: offers.filter(o => o.format === offer.format).length > 1
    readonly property bool isAppImage: offer.format === "appimage"
    // AppImage: estado do arquivo agora (tamanho, se existe, se já foi confirmado)
    readonly property var appImage: { AppImages.items; return isAppImage ? AppImages.item(offer.ref) : ({}) }
    // Aplicativo nativo do Perspicio OS: versão do repositório e atualização
    readonly property var nativeState: { Store.nativeRevision; Store.revision; return offer.format === "deb" ? Store.nativeStateFor(offer.ref) : ({}) }
    readonly property bool nativeUpdate: (nativeState.updateId ?? "") !== "" || nativeState.replaces === true

    function load(keep) {
        const previous = keep ? page.offer.id : undefined
        page.app = Store.app(page.appId)
        let index = page.offers.findIndex(o => previous !== undefined ? o.id === previous : o.installed)
        page.offerIndex = Math.max(0, index)
        loadInfo()
    }
    function loadInfo() {
        page.info = ({})
        if (page.offer.id !== undefined) Store.loadOfferInfo(page.offer)
    }
    function offerLabel(o) {
        const base = o.format === "deb" ? "DEB" : o.format === "appimage" ? "AppImage" : "Flatpak"
        if (offers.filter(x => x.format === o.format).length < 2) return base
        if (o.format === "appimage") return base + (o.version ? " · " + o.version : "")
        return base + " · " + (o.format === "deb" ? o.ref : o.origin + (o.scope === "user" ? " (" + qsTr("usuário") + ")" : ""))
    }

    onAppIdChanged: if (appId > 0) { flick.contentY = 0; load(false) }
    Connections {
        target: Store
        function onCatalogChanged() { if (page.appId > 0 && page.visible) page.load(true) }
        function onOfferInfo(offerId, info) { if (offerId === page.offer.id) page.info = info }
    }

    EmptyState {
        anchors.fill: parent
        visible: page.offers.length === 0
        message: qsTr("Este aplicativo não está mais no catálogo.")
    }

    PageScroll {
        id: flick
        anchors.fill: parent
        visible: page.offers.length > 0
        spacing: 16

        RowLayout {
            width: parent.width
            spacing: 20
            AppIcon { icon: page.app.icon ?? ""; size: 96 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    Layout.fillWidth: true
                    text: page.app.name ?? ""
                    color: Theme.text
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                }
                Text {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: page.offer.developer ?? ""
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 8
                    Repeater {
                        model: page.offers
                        delegate: ChoicePill {
                            id: choice
                            required property var modelData
                            required property int index
                            text: (choice.modelData.installed ? "✓ " : "") + page.offerLabel(choice.modelData)
                            checked: page.offerIndex === choice.index
                            onClicked: { page.offerIndex = choice.index; page.loadInfo() }
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.alignment: Qt.AlignVCenter
                Layout.fillWidth: false
                Layout.preferredWidth: 150
                spacing: 8
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.nativeUpdate && page.offer.installed === true
                    primary: true
                    available: !page.busy && !Store.preparing
                    text: page.busy ? qsTr("Em andamento…") : qsTr("Atualizar")
                    onClicked: Store.prepareNativeUpdate(page.nativeState)
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: !page.offer.installed && !page.isAppImage
                    available: !page.busy && !Store.preparing && page.info.found !== false
                    primary: true
                    text: page.busy ? qsTr("Em andamento…") : Store.preparing ? qsTr("Preparando…") : qsTr("Instalar")
                    onClicked: Store.prepareInstall(page.app.name, page.offer)
                }
                PillButton {
                    Layout.fillWidth: true
                    visible: page.offer.installed === true && !(page.isAppImage && page.appImage.missing === true)
                    primary: !page.nativeUpdate
                    text: qsTr("Abrir")
                    onClicked: page.isAppImage ? AppImages.run(page.offer.ref) : Store.launch(page.app.name, page.offer)
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.isAppImage
                    available: !AppImages.busy
                    text: qsTr("Substituir…")
                    onClicked: page.replaceAppImage(page.offer.ref)
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.isAppImage
                    text: qsTr("Remover")
                    onClicked: page.removeAppImage(page.appImage)
                }
                ActionButton {
                    Layout.fillWidth: true
                    visible: page.offer.installed === true && !page.isAppImage
                    available: !page.busy && !Store.preparing
                    text: page.busy ? qsTr("Em andamento…") : Store.preparing ? qsTr("Preparando…") : qsTr("Remover")
                    onClicked: Store.prepareRemove(page.app.name, page.offer)
                }
            }
        }

        Text {
            width: parent.width
            visible: text !== ""
            text: page.offer.summary ?? ""
            color: Theme.text
            font.pixelSize: Theme.fontLarge
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
        }

        // Informações do formato escolhido. O que a fonte não informa simplesmente não aparece.
        Rectangle {
            width: parent.width
            height: facts.implicitHeight + 24
            radius: Theme.menuRadius
            color: Theme.fieldBg
            Flow {
                id: facts
                x: 16
                y: 12
                width: parent.width - 32
                spacing: 12
                component Fact: Column {
                    id: fact
                    property string label
                    property string value
                    property int elide: Text.ElideRight
                    visible: value !== ""
                    width: Math.max(130, (facts.width - 36) / 4)
                    spacing: 2
                    Text { text: fact.label; color: Theme.subtext; font.pixelSize: Theme.fontCaption }
                    Text {
                        width: parent.width
                        text: fact.value
                        color: Theme.text
                        font.pixelSize: Theme.fontSmall
                        elide: fact.elide
                        textFormat: Text.PlainText
                    }
                }
                Fact {
                    label: qsTr("Estado")
                    value: page.isAppImage ? (page.appImage.missing ? qsTr("Arquivo não encontrado") : page.appImage.trusted ? qsTr("Importado") : qsTr("Importado, ainda não aberto"))
                         : page.offer.installed ? qsTr("Instalado") : page.info.found === false ? qsTr("Indisponível agora") : qsTr("Não instalado")
                }
                Fact { label: qsTr("Formato"); value: page.offer.format === "deb" ? "DEB" : page.isAppImage ? "AppImage" : "Flatpak" }
                Fact { label: page.isAppImage ? qsTr("Versão") : qsTr("Versão instalada"); value: page.offer.installedVersion ?? "" }
                Fact {
                    label: qsTr("Versão na fonte")
                    value: page.isAppImage ? "" : page.offer.format === "deb" ? (page.info.version ?? "") : (page.offer.version ?? "")
                }
                Fact {
                    label: qsTr("Origem")
                    value: page.isAppImage ? qsTr("Arquivo importado")
                         : page.info.origin || page.offer.origin || (page.offer.format === "deb" ? qsTr("Instalado fora do catálogo") : "")
                }
                Fact { label: page.offer.format === "deb" ? qsTr("Tamanho do pacote") : qsTr("Download"); value: !page.offer.installed && page.info.download > 0 ? App.formatSize(page.info.download) : "" }
                Fact {
                    label: qsTr("Tamanho no disco")
                    value: page.isAppImage ? (page.appImage.size > 0 ? App.formatSize(page.appImage.size) : "")
                         : page.info.installedSize > 0 ? App.formatSize(page.info.installedSize) : ""
                }
                Fact { label: qsTr("Licença"); value: page.offer.license ?? "" }
                Fact {
                    label: page.isAppImage ? qsTr("Arquivo") : page.offer.format === "deb" ? qsTr("Pacote") : qsTr("Identificador")
                    elide: page.isAppImage ? Text.ElideMiddle : Text.ElideRight
                    value: page.isAppImage ? App.displayPath(page.appImage.path ?? "")
                         : page.offer.format === "deb" ? page.offer.ref : (page.offer.ref ?? "").split("/")[1] ?? ""
                }
            }
        }

        // Capturas de tela: baixadas só ao abrir esta página, e só se a opção estiver ligada
        ListView {
            id: shots
            width: parent.width
            height: 220
            // Sem internet ou com todas as imagens fora do ar, a área some em vez de ficar vazia
            property int broken: 0
            visible: Settings.screenshots && count > 0 && broken < count
            onModelChanged: broken = 0
            orientation: ListView.Horizontal
            spacing: 12
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: Settings.screenshots ? (page.offer.screenshots ?? []) : []
            delegate: Rectangle {
                id: shot
                required property string modelData
                width: image.status === Image.Ready ? image.implicitWidth * height / Math.max(1, image.implicitHeight) : 330
                height: shots.height
                radius: Theme.itemRadius
                color: Theme.fieldBg
                border.color: Theme.border
                Image {
                    id: image
                    anchors.fill: parent
                    anchors.margins: 1
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectFit
                    source: shot.modelData
                    onStatusChanged: if (status === Image.Error) shots.broken++
                    Accessible.name: qsTr("Captura de tela")
                }
                Text {
                    anchors.centerIn: parent
                    visible: image.status !== Image.Ready
                    text: image.status === Image.Error ? qsTr("Imagem indisponível") : qsTr("Carregando…")
                    color: Theme.subtext
                    font.pixelSize: Theme.fontCaption
                }
                HoverHandler { cursorShape: Qt.PointingHandCursor }
                TapHandler { enabled: image.status === Image.Ready; onTapped: page.expandedShot = shot.modelData }
            }
        }

        Text {
            width: Math.min(parent.width, 760)
            visible: text !== ""
            text: page.offer.description ?? ""
            color: Theme.text
            font.pixelSize: Theme.fontBody
            lineHeight: 1.25
            wrapMode: Text.Wrap
            textFormat: Text.RichText
        }
        PillButton {
            visible: (page.offer.homepage ?? "") !== ""
            text: qsTr("Página oficial")
            onClicked: App.openLink(page.offer.homepage)
        }
    }

    // Captura ampliada
    Rectangle {
        anchors.fill: parent
        visible: page.expandedShot !== ""
        color: Theme.menuBg
        radius: Theme.itemRadius
        Image {
            anchors.fill: parent
            anchors.margins: 16
            asynchronous: true
            fillMode: Image.PreserveAspectFit
            source: page.expandedShot
        }
        TapHandler { onTapped: page.expandedShot = "" }
    }
}
