// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import PStore
import Perspicio.UI

// Confirmação da importação, com o que foi lido do AppImage sem executá-lo
GlassDialog {
    id: dialog

    property var info: ({})
    readonly property var same: info.sameName ?? []
    readonly property string replaceId: info.replaceId ?? ""
    readonly property bool duplicate: (info.identical ?? "") !== ""

    function openWith(i) { info = i; move.checked = false; open() }

    width: 460

    component Note: Text {
        Layout.fillWidth: true
        color: Theme.subtext
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            spacing: 14
            AppIcon { icon: dialog.info.icon ?? ""; size: 56 }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text { Layout.fillWidth: true; text: dialog.info.name ?? ""; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold; elide: Text.ElideRight; textFormat: Text.PlainText }
                Text {
                    Layout.fillWidth: true
                    text: [dialog.info.version ? qsTr("Versão %1").arg(dialog.info.version) + (dialog.info.versionGuessed ? " " + qsTr("(pelo nome do arquivo)") : "") : qsTr("Versão não informada"),
                           App.formatSize(dialog.info.size ?? 0)].join("  ·  ")
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                }
            }
        }
        Note { visible: text !== ""; text: dialog.info.comment ?? "" }
        Note { visible: dialog.duplicate; color: Theme.text; text: qsTr("Este mesmo arquivo já foi importado como «%1». Nada precisa ser feito.").arg(dialog.info.identical) }
        Note {
            visible: !dialog.duplicate && dialog.replaceId === "" && dialog.same.length > 0
            color: Theme.text
            text: qsTr("Já existe «%1»%2 na lista. Você pode substituí-lo ou manter os dois.").arg(dialog.same[0]?.name ?? "")
                      .arg(dialog.same[0]?.version ? " " + dialog.same[0].version : "")
        }
        Note { visible: dialog.info.compatible === false; color: Theme.danger; text: qsTr("Este AppImage foi feito para outro tipo de processador e não deve abrir neste computador.") }
        Note { visible: dialog.info.needsFuse2 === true; color: Theme.danger; text: qsTr("Para abrir, este AppImage precisa da biblioteca libfuse2, que não está instalada (pacote libfuse2t64).") }
        Note { visible: dialog.info.type === 1; text: qsTr("Formato antigo (tipo 1): o nome vem do arquivo e não há ícone.") }
        SettingRow {
            visible: !dialog.duplicate && !dialog.info.inFolder
            text: qsTr("Mover em vez de copiar")
            description: move.checked ? qsTr("O arquivo sai da pasta de origem.") : qsTr("O arquivo original fica onde está.")
            SettingSwitch { id: move; Accessible.name: qsTr("Mover em vez de copiar") }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 6
            spacing: 8
            PillButton { text: dialog.duplicate ? qsTr("Fechar") : qsTr("Cancelar"); onClicked: dialog.close() }
            PillButton {
                visible: !dialog.duplicate && dialog.replaceId === "" && dialog.same.length > 0
                text: qsTr("Manter os dois")
                onClicked: { dialog.close(); AppImages.importInspected(move.checked) }
            }
            PillButton {
                visible: !dialog.duplicate
                primary: true
                text: dialog.replaceId !== "" || dialog.same.length > 0 ? qsTr("Substituir") : qsTr("Importar")
                onClicked: {
                    dialog.close()
                    if (dialog.replaceId !== "") AppImages.replaceWithInspected(dialog.replaceId, move.checked)
                    else if (dialog.same.length > 0) AppImages.replaceWithInspected(dialog.same[0].id, move.checked)
                    else AppImages.importInspected(move.checked)
                }
            }
        }
    }
}
