// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plasma wallpaper wrapper around Rain.qml. Works as the lock screen
// wallpaper (kscreenlockerrc [Greeter] WallpaperPlugin=neomycin.dnamatrix)
// and as a desktop wallpaper. Each screen gets its own rain.

import QtQuick
import org.kde.plasma.plasmoid

WallpaperItem {
    id: root

    Rain {
        anchors.fill: parent
        fontPointSize: root.configuration.FontSize
        motifRate: root.configuration.MotifChance
        motifMax: root.configuration.MaxMotifs
        labels: root.configuration.Labels
        delay: root.configuration.Delay
        backgroundColor: root.configuration.BackgroundColor
    }
}
