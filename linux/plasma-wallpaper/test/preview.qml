// SPDX-License-Identifier: GPL-3.0-or-later
//
// Run the rain in a plain window, without Plasma or the lock screen:
//   /usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/preview.qml
// Save a frame instead (works headless with QT_QPA_PLATFORM=offscreen):
//   ... preview.qml -- --size 2560x1440 --grab /tmp/rain.png --after 3000

import QtQuick
import QtQuick.Window
import "../neomycin.dnamatrix/contents/ui"

Window {
    id: win

    function arg(name, fallback) {
        var a = Qt.application.arguments;
        var i = a.indexOf(name);
        return (i >= 0 && i + 1 < a.length) ? a[i + 1] : fallback;
    }

    property var size: arg("--size", "1280x720").split("x")
    property string grabPath: arg("--grab", "")
    property int grabAfter: parseInt(arg("--after", "3000"))

    width: parseInt(size[0])
    height: parseInt(size[1])
    visible: true
    color: "black"
    title: "dnamatrix rain preview"

    Rain {
        id: rain
        anchors.fill: parent
        fontPointSize: parseFloat(win.arg("--font", "19"))
    }

    Timer {
        running: win.grabPath !== ""
        interval: win.grabAfter
        onTriggered: rain.grabToImage(function (result) {
            result.saveToFile(win.grabPath);
            console.info("saved", win.grabPath, "grid", rain.gridCols + "x" + rain.gridLines,
                        "cell", rain.cw.toFixed(2) + "x" + rain.ch);
            Qt.quit();
        })
    }
}
