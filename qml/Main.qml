// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PStore
import Perspicio.UI

GlassWindow {
    id: win

    property string page: "home"           // home, explore, native, installed, appimages, updates, search
    property var detailsId: 0              // > 0: página do aplicativo por cima da seção atual
    readonly property bool modalOpen: plan.opened || error.opened || importer.opened || picker.opened || trust.opened || removeAppImage.opened || about.opened
    readonly property real glassAlpha: Theme.blur && Settings.blur ? Settings.opacity / 100 : Math.max(0.95, Settings.opacity / 100)
    readonly property var titles: ({
        home: qsTr("Início"), explore: qsTr("Explorar"), native: qsTr("Apps nativos"), installed: qsTr("Instalados"),
        appimages: "AppImages", updates: qsTr("Atualizações"), search: qsTr("Pesquisa")
    })

    visible: true
    width: 1040
    height: 680
    minimumWidth: 760
    minimumHeight: 480
    title: "PStore"
    frameColor: Qt.rgba(Theme.windowBg.r, Theme.windowBg.g, Theme.windowBg.b, glassAlpha)

    Binding { target: Theme; property: "scheme"; value: Settings.theme }
    Binding { target: Theme; property: "reduceTransparency"; value: !Settings.blur }

    // Pedido de fora (pstore --app): resolvido de novo se o catálogo for refeito logo depois, porque os números mudam
    property string requestedApp
    function showRequested() {
        const id = Store.appIdForKey(requestedApp)
        if (id > 0) {
            detailsId = id
        } else if (!Store.indexing) {
            detailsId = 0
            toast.show(qsTr("Este aplicativo não está no catálogo da PStore."))
            requestedApp = ""
        }
    }
    function go(p) {
        requestedApp = ""
        detailsId = 0
        if (p !== "search") searchField.clear()
        page = p
    }
    function showApp(id) { requestedApp = ""; detailsId = id }
    function back() {
        requestedApp = ""
        if (detailsId > 0) detailsId = 0
        else if (page === "search") go("home")
    }

    Connections {
        target: Store
        // Com a janela de configurações em uso, a pergunta aparece nela
        function onConfirmationRequested(request) { if (!App.settingsActive()) plan.openWith(request) }
        function onFailed(title, message, details) { if (!App.settingsActive()) error.show(title, message, details) }
        function onNotify(message) { toast.show(message) }
        function onCatalogChanged() { if (win.requestedApp !== "") win.showRequested() }
    }
    Connections {
        target: AppImages
        function onInspected(info) { win.go("appimages"); importer.openWith(info) }
        function onTrustRequested(item) {
            trust.itemId = item.id
            if (item.changed)
                trust.openWith(qsTr("%1 foi alterado").arg(item.name),
                               qsTr("O conteúdo deste arquivo não é mais o mesmo que você confirmou. Ele pode ter sido trocado ou modificado fora da PStore. Continue só se você sabe o que mudou e confia na origem:\n\n%1").arg(App.displayPath(item.path)),
                               qsTr("Confiar e abrir"))
            else
                trust.openWith(qsTr("Abrir %1 pela primeira vez?").arg(item.name),
                               qsTr("AppImages não passam pela verificação dos repositórios e rodam com acesso aos seus arquivos. Continue só se você confia em quem forneceu este arquivo:\n\n%1").arg(App.displayPath(item.path)),
                               qsTr("Confiar e abrir"))
        }
        function onFinished(message) { toast.show(message) }
        function onFailed(title, message) { error.show(title, message, "") }
    }
    Connections {
        target: App
        function onNotify(message) { toast.show(message) }
        function onImportRequested(path) { win.go("appimages"); AppImages.inspectPath(path) }
        function onShowAppRequested(key) {
            if (win.modalOpen) return     // uma pergunta aberta não some por um pedido de fora
            win.go("home")
            win.requestedApp = key
            win.showRequested()
        }
        function onRunAppImageRequested(id) { win.go("appimages"); AppImages.run(id) }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        // Os botões da Perspicio UI não retêm o clique: com o conteúdo ativo, clicar num botão de
        // um diálogo também acionaria o que está atrás dele
        enabled: !win.modalOpen

        Sidebar {
            title: "PStore"
            cornerRadius: win.innerCornerRadius
            Layout.preferredWidth: Theme.sidebarWidth
            Layout.fillHeight: true

            component Section: SidebarItem {
                id: item
                property string key
                property string glyph: key
                text: win.titles[key]
                iconSource: "image://glyph/" + glyph + "/" + Theme.text.toString().slice(-6)
                current: win.page === item.key
                onClicked: win.go(item.key)
            }
            Section { key: "home" }
            Section { key: "explore" }
            Section { key: "native" }
            Section { key: "installed" }
            Section { key: "appimages"; glyph: "appimage" }
            Section {
                key: "updates"
                glyph: "update"
                Text {
                    visible: Store.updateCount > 0
                    text: Store.updateCount
                    color: Theme.subtext
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            TitleBar {
                id: titleBar
                leftMargin: win.detailsId > 0 ? 10 : 18
                IconButton {
                    visible: win.detailsId > 0
                    icon: "back"
                    accessibleName: qsTr("Voltar")
                    onClicked: win.back()
                }
                Text {
                    Layout.fillWidth: true
                    text: win.titles[win.page]
                    color: Theme.text
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Accessible.role: Accessible.Heading
                }
                SearchField {
                    id: searchField
                    placeholderText: qsTr("Pesquisar aplicativos")
                    Layout.preferredWidth: Math.min(260, titleBar.width * 0.38)
                    onTextEdited: searchDelay.restart()
                    onAccepted: searchDelay.apply()
                    Keys.onEscapePressed: win.go("home")
                }
                Timer {
                    id: searchDelay
                    interval: 120
                    function apply() {
                        stop()
                        if (searchField.text.trim() !== "") {
                            win.detailsId = 0
                            win.page = "search"
                        } else if (win.page === "search") {
                            win.page = "home"
                        }
                    }
                    onTriggered: apply()
                }
                IconButton {
                    id: menuButton
                    icon: "more"
                    accessibleName: qsTr("Menu")
                    onClicked: mainMenu.popup(menuButton, menuButton.width - Theme.menuWidth, menuButton.height + 4)
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // Cada seção só é criada na primeira visita
                component Slot: Loader {
                    id: slot
                    property bool wanted
                    property bool seen: false
                    anchors.fill: parent
                    active: seen || wanted
                    visible: wanted && win.detailsId === 0
                    onWantedChanged: if (wanted) seen = true
                }
                Slot {
                    wanted: win.page === "home"
                    sourceComponent: HomePage {
                        onAppClicked: id => win.showApp(id)
                        onCategoryClicked: category => { win.go("explore"); explore.item.category = category }
                        onNativeClicked: win.go("native")
                    }
                }
                Slot { id: explore; wanted: win.page === "explore"; sourceComponent: BrowsePage { onAppClicked: id => win.showApp(id) } }
                Slot { wanted: win.page === "native"; sourceComponent: NativePage { onAppClicked: id => win.showApp(id) } }
                Slot { wanted: win.page === "installed"; sourceComponent: BrowsePage { mode: "installed"; onAppClicked: id => win.showApp(id) } }
                Slot {
                    wanted: win.page === "search"
                    sourceComponent: BrowsePage { mode: "search"; search: win.page === "search" ? searchField.text.trim() : search; onAppClicked: id => win.showApp(id) }
                }
                Slot { wanted: win.page === "updates"; sourceComponent: UpdatesPage { onAppClicked: id => win.showApp(id) } }
                Slot {
                    wanted: win.page === "appimages"
                    sourceComponent: AppImagesPage {
                        onImportRequested: win.chooseAppImage("")
                        onReplaceRequested: id => win.chooseAppImage(id)
                        onRemoveRequested: item => win.askRemoveAppImage(item)
                        onAppClicked: id => win.showApp(id)
                    }
                }
                Loader {
                    id: details
                    anchors.fill: parent
                    active: win.detailsId > 0
                    sourceComponent: DetailsPage {
                        appId: win.detailsId
                        onReplaceAppImage: id => win.chooseAppImage(id)
                        onRemoveAppImage: item => win.askRemoveAppImage(item)
                    }
                }
            }

            OperationBar { Layout.fillWidth: true }
        }
    }

    function askRemoveAppImage(item) {
        removeAppImage.itemId = item.id
        removeAppImage.openWith(qsTr("Remover %1?").arg(item.name),
            qsTr("O arquivo vai para a lixeira e sai do menu de aplicativos. As configurações e os dados pessoais do aplicativo não são apagados."), qsTr("Remover"))
    }
    // Importar e substituir usam o mesmo seletor
    function chooseAppImage(replaceId) {
        if (AppImages.busy) return
        picker.replaceId = replaceId
        picker.openAt(App.downloadsFolder)
    }

    GlassMenu {
        id: mainMenu
        GlassMenuItem { text: qsTr("Atualizar catálogos"); enabled: !Store.refreshing && Store.current.title === undefined; onTriggered: { toast.show(qsTr("Atualizando os catálogos…")); Store.refresh(true) } }
        GlassMenuItem { text: qsTr("Importar AppImage…"); enabled: !AppImages.busy; onTriggered: win.chooseAppImage("") }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Fontes de aplicativos…"); onTriggered: App.openSettings("sources") }
        GlassMenuItem { text: qsTr("Configurações…"); onTriggered: App.openSettings("appearance") }
        GlassMenuItem { text: qsTr("Sobre a PStore"); onTriggered: about.open() }
        GlassMenuSeparator {}
        GlassMenuItem { text: qsTr("Sair"); onTriggered: win.close() }
    }

    // Fechar no meio de uma operação: o serviço do sistema termina o DEB sozinho, mas a pessoa
    // precisa saber que ela continua
    onClosing: close => {
        if (Store.current.title !== undefined && Store.current.kind !== undefined && !leave.accepted) {
            close.accepted = false
            leave.openWith(qsTr("Há uma operação em andamento"), qsTr("Espere «%1» terminar antes de fechar, ou cancele a operação.").arg(Store.current.title), qsTr("Fechar mesmo assim"))
        }
    }

    component Cmd: Shortcut { enabled: !win.modalOpen; context: Qt.WindowShortcut }
    Cmd { sequence: "Ctrl+F"; onActivated: { searchField.forceActiveFocus(); searchField.selectAll() } }
    Cmd { sequence: "Ctrl+O"; onActivated: win.chooseAppImage("") }
    Cmd { sequence: "Ctrl+R"; onActivated: Store.refresh(true) }
    Cmd { sequence: "Ctrl+,"; onActivated: App.openSettings("appearance") }
    Cmd { sequence: "Ctrl+Q"; onActivated: win.close() }
    Cmd { sequences: ["Escape", "Alt+Left"]; enabled: !win.modalOpen && (win.detailsId > 0 || win.page === "search"); onActivated: win.back() }

    PlanDialog { id: plan }
    ErrorDialog { id: error }
    ImportDialog { id: importer }
    ConfirmDialog {
        id: trust
        property string itemId
        danger: false
        onConfirmed: AppImages.trustAndRun(itemId)
    }
    ConfirmDialog {
        id: removeAppImage
        property string itemId
        onConfirmed: {
            // A ficha de um AppImage que só existia como arquivo deixa de existir
            const app = win.detailsId > 0 ? Store.app(win.detailsId) : ({})
            if (Store.appIdForAppImage(itemId) === win.detailsId && (app.offers ?? []).length <= 1) win.detailsId = 0
            AppImages.remove(itemId)
        }
    }
    ConfirmDialog {
        id: leave
        property bool accepted: false
        cancelText: qsTr("Voltar")
        onConfirmed: { accepted = true; win.close() }
    }
    AboutDialog {
        id: about
        appName: "PStore"
        version: App.version
        iconSource: "qrc:/pstore/icons/pstore.svg"
        description: qsTr("Your apps. Your choice.\nLoja de aplicativos do Perspicio OS")
        details: qsTr("Software livre · Licença MIT\nSem anúncios, sem rastreamento, sem contas.")
    }
    FilePicker {
        id: picker
        property string replaceId
        title: replaceId === "" ? qsTr("Importar AppImage") : qsTr("Escolher a nova versão")
        acceptText: replaceId === "" ? qsTr("Importar") : qsTr("Escolher")
        onFileChosen: path => AppImages.inspectPath(path, replaceId)
    }

    DropArea {
        id: drop
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: event => {
            const files = event.urls.filter(u => u.toString().startsWith("file:"))
            if (files.length === 0) return
            event.accept(Qt.CopyAction)
            win.go("appimages")
            if (files.length > 1) toast.show(qsTr("Importe um arquivo por vez: usando o primeiro."))
            AppImages.inspect(files[0])
        }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: 10
        visible: drop.containsDrag
        z: 90
        radius: Theme.dialogRadius
        color: Theme.menuBg
        border.color: Theme.accent
        border.width: 2
        Text { anchors.centerIn: parent; text: qsTr("Solte o AppImage aqui para importar"); color: Theme.text; font.pixelSize: Theme.fontTitle }
    }
    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Store.current.title !== undefined ? 80 : 30
        z: 100
    }
}
