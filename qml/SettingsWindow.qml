// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Configurações, no mesmo padrão do PMedia. Tudo é salvo na hora.
GlassWindow {
    id: settings

    property string page: "appearance"
    readonly property var titles: ({ appearance: qsTr("Aparência"), store: qsTr("Loja e privacidade"), sources: qsTr("Fontes de aplicativos") })

    width: 820
    height: 580
    minimumWidth: 660
    minimumHeight: 440
    title: qsTr("Configurações da PStore")
    frameColor: Qt.rgba(Theme.windowBg.r, Theme.windowBg.g, Theme.windowBg.b,
                        Theme.blur && Settings.blur ? Settings.opacity / 100 : Math.max(0.95, Settings.opacity / 100))
    onPageChanged: if (page === "sources") Store.loadSources()

    Shortcut { sequence: "Escape"; onActivated: settings.close() }

    component Heading: Text {
        Layout.fillWidth: true
        Layout.topMargin: 14
        Layout.bottomMargin: 2
        color: Theme.subtext
        font.pixelSize: Theme.fontCaption
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    component Line: Separator { Layout.fillWidth: true }
    component Note: Text {
        Layout.fillWidth: true
        Layout.topMargin: 6
        color: Theme.subtext
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        Sidebar {
            title: qsTr("Configurações")
            cornerRadius: settings.innerCornerRadius
            Layout.preferredWidth: Theme.sidebarWidth
            Layout.fillHeight: true
            component PageItem: SidebarItem {
                id: item
                property string key
                property string glyph
                text: settings.titles[key]
                iconSource: "image://glyph/" + glyph + "/" + Theme.text.toString().slice(-6)
                current: settings.page === item.key
                onClicked: settings.page = item.key
            }
            PageItem { key: "appearance"; glyph: "theme" }
            PageItem { key: "store"; glyph: "adjust" }
            PageItem { key: "sources"; glyph: "sources" }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0
            TitleBar {
                leftMargin: 18
                Text { Layout.fillWidth: true; text: settings.titles[settings.page]; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; Accessible.role: Accessible.Heading }
            }
            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: (settings.page === "appearance" ? appearance : settings.page === "store" ? store : sources).implicitHeight + 28
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator {}

                ColumnLayout {
                    id: appearance
                    visible: settings.page === "appearance"
                    x: 22
                    width: flick.width - 44
                    spacing: 0
                    Heading { text: qsTr("JANELA") }
                    SettingRow {
                        text: qsTr("Tema")
                        description: qsTr("Claro, escuro ou igual ao sistema.")
                        OptionSelector {
                            options: [{ value: "system", text: qsTr("Igual ao sistema") }, { value: "light", text: qsTr("Claro") }, { value: "dark", text: qsTr("Escuro") }]
                            value: Settings.theme
                            onActivated: v => Settings.theme = v
                        }
                    }
                    Line {}
                    SettingRow {
                        text: qsTr("Transparência do fundo")
                        description: qsTr("Opacidade da janela. Mínimo de 74%.")
                        Row {
                            spacing: 10
                            GlassSlider {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 160
                                from: 74; to: 100; stepSize: 1
                                value: Settings.opacity
                                onMoved: Settings.opacity = Math.round(value)
                                Accessible.name: qsTr("Opacidade do fundo")
                            }
                            Text { anchors.verticalCenter: parent.verticalCenter; width: 44; text: Settings.opacity + "%"; color: Theme.text; font.pixelSize: Theme.fontBody }
                        }
                    }
                    Line {}
                    SettingRow {
                        text: qsTr("Desfoque do fundo")
                        description: qsTr("Feito pelo KDE Plasma. Desligado, o fundo fica mais firme (95%).")
                        SettingSwitch { checked: Settings.blur; Accessible.name: qsTr("Desfoque do fundo"); onToggled: c => Settings.blur = c }
                    }
                    Line {}
                    SettingRow {
                        text: qsTr("Cor de destaque")
                        description: qsTr("Segue a cor de destaque escolhida nas configurações do sistema.")
                        Rectangle { width: 26; height: 26; radius: 13; color: Theme.accent; border.color: Theme.border }
                    }
                }

                ColumnLayout {
                    id: store
                    property int cacheRevision: 0
                    visible: settings.page === "store"
                    x: 22
                    width: flick.width - 44
                    spacing: 0
                    Heading { text: qsTr("CATÁLOGO") }
                    SettingRow {
                        text: qsTr("Atualizar os catálogos em segundo plano")
                        description: qsTr("No máximo uma vez por dia, com a PStore aberta. Só baixa as listas; nenhum aplicativo é instalado ou atualizado sozinho.")
                        SettingSwitch { checked: Settings.autoRefresh; Accessible.name: qsTr("Atualizar os catálogos em segundo plano"); onToggled: c => Settings.autoRefresh = c }
                    }
                    Heading { text: qsTr("PRIVACIDADE") }
                    SettingRow {
                        text: qsTr("Mostrar capturas de tela")
                        description: qsTr("São baixadas do endereço indicado pelo catálogo ao abrir a página de um aplicativo. Desligado, a PStore não baixa imagem nenhuma.")
                        SettingSwitch { checked: Settings.screenshots; Accessible.name: qsTr("Mostrar capturas de tela"); onToggled: c => Settings.screenshots = c }
                    }
                    Line {}
                    SettingRow {
                        text: qsTr("Imagens guardadas")
                        description: { store.cacheRevision; settings.page; return qsTr("%1 de no máximo 64 MB.").arg(App.imageCacheSize()) }
                        PillButton { text: qsTr("Apagar"); onClicked: { App.clearImageCache(); store.cacheRevision++ } }
                    }
                    Note { text: qsTr("A PStore não tem contas, anúncios nem telemetria. Ela só se conecta aos repositórios configurados neste computador e aos endereços das capturas de tela.") }
                }

                ColumnLayout {
                    id: sources
                    visible: settings.page === "sources"
                    x: 22
                    width: flick.width - 44
                    spacing: 0
                    Heading { text: "FLATPAK" }
                    Note {
                        visible: !Store.flatpakAvailable
                        text: qsTr("O Flatpak não está instalado neste computador.")
                    }
                    SettingRow {
                        visible: Store.flatpakAvailable && !Store.hasFlathub
                        text: "Flathub"
                        description: qsTr("O principal repositório de aplicativos Flatpak ainda não está configurado.")
                        PillButton { text: qsTr("Adicionar…"); onClicked: Store.prepareAddFlathub() }
                    }
                    Repeater {
                        model: Store.sources.filter(s => s.kind === "flatpak")
                        delegate: SettingRow {
                            id: remote
                            required property var modelData
                            text: remote.modelData.name
                            description: remote.modelData.detail + (remote.modelData.verified ? "" : qsTr(" · sem verificação de assinatura"))
                            PillButton { text: remote.modelData.enabled ? qsTr("Desligar…") : qsTr("Ligar…"); onClicked: Store.prepareEnableRemote(remote.modelData, !remote.modelData.enabled) }
                        }
                    }
                    Heading { text: qsTr("APT (DEB)") }
                    Note { Layout.topMargin: 0; Layout.bottomMargin: 4; text: qsTr("Repositórios do sistema, só para consulta. Alterá-los pode deixar o computador sem atualizações de segurança, por isso a PStore não os modifica.") }
                    Note {
                        visible: Store.sources.filter(s => s.kind === "apt").length === 0
                        text: qsTr("O serviço de pacotes não informou a lista. As fontes continuam valendo; elas ficam em /etc/apt.")
                    }
                    Repeater {
                        model: Store.sources.filter(s => s.kind === "apt")
                        delegate: SettingRow {
                            id: repo
                            required property var modelData
                            text: repo.modelData.name
                            description: repo.modelData.detail
                            Text { text: repo.modelData.enabled ? qsTr("Ligado") : qsTr("Desligado"); color: Theme.subtext; font.pixelSize: Theme.fontSmall }
                        }
                    }
                }
            }
        }
    }

    // Confirmações pedidas a partir desta janela aparecem nela
    Connections {
        target: Store
        enabled: settings.active
        function onConfirmationRequested(request) { plan.openWith(request) }
        function onFailed(title, message, details) { error.show(title, message, details) }
    }
    PlanDialog { id: plan }
    ErrorDialog { id: error }
}
