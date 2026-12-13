// SPDX-License-Identifier: GPL-3.0-or-later
//
// Settings page shown in System Settings (wallpaper or Screen Locking).

import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kquickcontrols as KQuickControls
import org.kde.kirigami as Kirigami

Kirigami.FormLayout {
    id: root
    twinFormLayouts: parentLayout

    // System Settings passes these two to every wallpaper settings page
    // (kcm_screenlocker WallpaperConfig.qml). Without them it logs "Cannot
    // assign to non-existent property" and stops before it hooks up the
    // cfg_ change signals, so edits would not be saved.
    property var configDialog
    property var wallpaperConfiguration

    property alias cfg_FontSize: fontSize.value
    property alias cfg_MotifChance: motifChance.value
    property alias cfg_MaxMotifs: maxMotifs.value
    property alias cfg_Labels: labels.checked
    property alias cfg_Delay: delay.value
    property alias cfg_BackgroundColor: background.color
    property alias formLayout: root

    QQC2.SpinBox {
        id: fontSize
        Kirigami.FormData.label: "Font size:"
        from: 6
        to: 72
    }
    QQC2.SpinBox {
        id: motifChance
        Kirigami.FormData.label: "Motif chance (%):"
        from: 0
        to: 100
    }
    QQC2.SpinBox {
        id: maxMotifs
        Kirigami.FormData.label: "Most motifs at once (0 = no limit):"
        from: 0
        to: 50
    }
    QQC2.CheckBox {
        id: labels
        Kirigami.FormData.label: "Labels:"
        text: "Name each motif next to it"
    }
    QQC2.SpinBox {
        id: delay
        Kirigami.FormData.label: "Delay (x 10 ms, higher is slower):"
        from: 1
        to: 50
    }
    KQuickControls.ColorButton {
        id: background
        Kirigami.FormData.label: "Background:"
        dialogTitle: "Select Background Color"
    }
}
