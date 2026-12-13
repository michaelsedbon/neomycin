// SPDX-License-Identifier: GPL-3.0-or-later
//
// Draws the dnamatrix rain (rain.js) on a terminal-like grid. Every tick
// the whole picture moves down one row, so the row items are a ring: the
// bottom one is reused as the new top row, the rest only change their y.
// A row's text is laid out again only when it is new or a highlight in it
// switched on or off, which keeps this cheap enough to run for hours on
// every screen of the lock screen.

pragma ComponentBehavior: Bound

import QtQuick
import "rain.js" as Engine

Item {
    id: root

    property real fontPointSize: 19
    property int motifRate: 35      // dnamatrix -d
    property int motifMax: 3        // dnamatrix -D
    property bool labels: true      // false = dnamatrix -X
    property int delay: 7           // dnamatrix -u: one tick per delay * 10 ms
    property color backgroundColor: "#000000"
    property bool running: true

    // filled in by rebuild()
    property var engine: null
    property int gridCols: 0
    property int gridLines: 0
    property int topSlot: 0            // ring slot that shows screen row 0
    readonly property real cw: metrics.advanceWidth("MMMMMMMMMM") / 10
    readonly property real ch: Math.ceil(metrics.height)
    readonly property real offX: Math.floor((width - gridCols * cw) / 2)
    readonly property real offY: Math.floor((height - gridLines * ch) / 2)

    readonly property font plainFont: Qt.font({
        family: "monospace",
        pointSize: fontPointSize > 0 ? fontPointSize : 19
    })
    readonly property font boldFont: Qt.font({
        family: "monospace",
        pointSize: fontPointSize > 0 ? fontPointSize : 19,
        bold: true
    })

    clip: true

    FontMetrics {
        id: metrics
        font: root.plainFont
    }

    Rectangle {
        anchors.fill: parent
        color: root.backgroundColor
    }

    Repeater {
        id: rows
        model: root.gridLines
        delegate: Text {
            x: root.offX
            height: root.ch
            font: root.plainFont
            textFormat: Text.StyledText
            lineHeightMode: Text.FixedHeight
            lineHeight: root.ch
        }
    }

    Repeater {
        id: callouts
        model: 24
        delegate: Item {
            visible: false
            property alias color: whisk.color
            property alias whisker: whisk.text
            property alias label: lbl.text
            property alias labelX: box.x
            property alias labelY: box.y

            Text {
                id: whisk
                font: root.boldFont
                textFormat: Text.PlainText
                lineHeightMode: Text.FixedHeight
                lineHeight: root.ch
            }
            Rectangle {
                id: box
                color: root.backgroundColor
                width: lbl.text.length * root.cw
                height: root.ch
                Text {
                    id: lbl
                    color: whisk.color
                    font: root.boldFont
                    textFormat: Text.PlainText
                    lineHeightMode: Text.FixedHeight
                    lineHeight: root.ch
                }
            }
        }
    }

    function placeRows() {
        for (var s = 0; s < rows.count; s++) {
            var it = rows.itemAt(s);
            if (it) {
                it.y = offY + ((s - topSlot + gridLines) % gridLines) * ch;
            }
        }
    }

    function paint() {
        var e = engine;
        if (!e || rows.count !== e.lines) {
            return;
        }
        for (var r = 0; r < e.lines; r++) {
            if (e.dirty[r]) {
                rows.itemAt((topSlot + r) % e.lines).text = Engine.rowStyled(e, r);
            }
        }
        placeRows();
        for (var n = 0; n < callouts.count; n++) {
            var c = callouts.itemAt(n);
            var p = n < e.placed.length ? e.placed[n] : null;
            if (!p) {
                c.visible = false;
                continue;
            }
            c.color = p.color;
            c.x = offX + p.bcol * cw;
            c.y = offY + p.srow * ch;
            c.whisker = p.whisker;
            c.label = p.text;
            c.labelX = (p.textCol - p.bcol) * cw;
            c.labelY = (p.mid - p.srow) * ch;
            c.visible = true;
        }
    }

    function step() {
        if (!engine) {
            return;
        }
        Engine.tick(engine);
        topSlot = (topSlot - 1 + gridLines) % gridLines;
        paint();
    }

    function rebuild() {
        if (width <= 0 || height <= 0 || cw <= 0 || ch <= 0) {
            return;
        }
        engine = null;
        gridCols = Math.max(2, Math.floor(width / cw));
        gridLines = Math.max(6, Math.floor(height / ch));
        var e = Engine.create(gridCols, gridLines, {
            motifRate: motifRate,
            motifMax: motifMax,
            labels: labels
        });
        // Run one screen's worth of ticks first, so the rain is already
        // falling everywhere when the lock screen appears.
        for (var k = 0; k < gridLines; k++) {
            Engine.tick(e);
        }
        Engine.markAllDirty(e);
        topSlot = 0;
        engine = e;
        paint();
        // one line per screen when the rain starts or the screen resizes,
        // so the lock screen's log shows the plugin is running
        console.info("dnamatrix rain:", gridCols + "x" + gridLines, "cells of",
                     cw.toFixed(2) + "x" + ch, "px");
    }

    Timer {
        id: rebuildLater
        interval: 50
        onTriggered: root.rebuild()
    }

    Timer {
        interval: Math.max(10, root.delay * 10)
        repeat: true
        running: root.running && root.engine !== null
        onTriggered: root.step()
    }

    onWidthChanged: rebuildLater.restart()
    onHeightChanged: rebuildLater.restart()
    onCwChanged: rebuildLater.restart()
    onChChanged: rebuildLater.restart()
    onMotifRateChanged: rebuildLater.restart()
    onMotifMaxChanged: rebuildLater.restart()
    onLabelsChanged: rebuildLater.restart()
    Component.onCompleted: rebuildLater.restart()
}
