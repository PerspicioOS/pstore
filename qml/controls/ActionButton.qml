// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import Perspicio.UI

// PillButton que fica apagado quando a ação não está disponível. "available" é separado de
// "enabled", que também é desligado enquanto um diálogo está aberto (sem mudar a aparência).
PillButton {
    property bool available: true
    enabled: available
    opacity: available ? 1 : Theme.opacityDisabled
}
