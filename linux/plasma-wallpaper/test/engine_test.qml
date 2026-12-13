// SPDX-License-Identifier: GPL-3.0-or-later
//
// Checks the rain engine without drawing anything. Exit code 0 = pass.
//   QT_QPA_PLATFORM=offscreen /usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/engine_test.qml

import QtQuick
import "../neomycin.dnamatrix/contents/ui/rain.js" as Engine
import "../neomycin.dnamatrix/contents/ui/motifs.js" as M

QtObject {
    property int failures: 0

    function check(name, ok, detail) {
        console.info((ok ? "  ok   " : "  FAIL ") + name + (detail ? " -- " + detail : ""));
        if (!ok) failures++;
    }

    // Visible width of a StyledText row: tags removed, one cell per entity.
    function cellsOf(styled) {
        return styled.replace(/<[^>]*>/g, "").replace(/&[a-z]+;/g, "x").length;
    }

    Component.onCompleted: {
        var cols = 168, lines = 41, ticks = 3000;
        var e = Engine.create(cols, lines, { motifRate: 35, motifMax: 3, labels: true });
        var badBase = 0, oddCells = 0, overlaps = 0, badWidth = 0, badDirty = 0;
        var hlTicks = 0, labelTicks = 0, maxLabels = 0, shortHl = 0;
        var prevRows = null;

        for (var t = 0; t < ticks; t++) {
            Engine.tick(e);
            var anyHl = false;
            for (var j = 0; j < cols; j++) {
                if (j % 2 === 1) {
                    if (e.grid[j] !== null) oddCells++;
                    continue;
                }
                for (var i = 0; i < lines; i++) {
                    var c = e.grid[j][i];
                    // a motif cell always carries that motif's base
                    if (c.m >= 0 && c.v !== M.MOTIFS[c.m].seq.charCodeAt(c.p)) badBase++;
                    if (e.hl[j][i] >= 0) anyHl = true;
                }
                // a highlighted run is at least 3 bases long
                var run = 0;
                for (i = 0; i <= lines; i++) {
                    var h = i < lines ? e.hl[j][i] : -1;
                    if (h >= 0 && run > 0 && e.hl[j][i - 1] === h) { run++; continue; }
                    if (run > 0 && run < 3) shortHl++;
                    run = h >= 0 ? 1 : 0;
                }
            }
            if (anyHl) hlTicks++;
            if (e.placed.length > 0) labelTicks++;
            maxLabels = Math.max(maxLabels, e.placed.length);

            // labels never share a cell and stay on screen
            var used = {};
            for (var n = 0; n < e.placed.length; n++) {
                var p = e.placed[n];
                var cells = [];
                var nrows = p.whisker === "" ? 0 : p.whisker.split("\n").length;
                for (var r = 0; r < nrows; r++) {
                    if (p.srow + r !== p.mid) cells.push((p.srow + r) + ":" + p.bcol);
                }
                for (var k = 0; k < p.text.length; k++) cells.push(p.mid + ":" + (p.textCol + k));
                for (k = 0; k < cells.length; k++) {
                    if (used[cells[k]]) overlaps++;
                    used[cells[k]] = 1;
                }
                if (p.textCol < 0 || p.textCol + p.text.length > cols) overlaps++;
            }

            // every row is exactly cols cells wide, and a row not marked
            // dirty looks exactly like the row above it did last tick
            var rowsNow = [];
            for (i = 0; i < lines; i++) {
                var s = Engine.rowStyled(e, i);
                rowsNow.push(s);
                if (cellsOf(s) !== cols) badWidth++;
                if (prevRows && !e.dirty[i] && s !== prevRows[i - 1]) badDirty++;
            }
            prevRows = rowsNow;
        }

        check("motif cells carry the motif's base", badBase === 0, badBase + " bad");
        check("odd columns stay empty", oddCells === 0, oddCells + " filled");
        check("highlights are 3+ bases", shortHl === 0, shortHl + " short");
        check("motifs get highlighted", hlTicks > ticks / 4, hlTicks + "/" + ticks + " ticks");
        check("motifs get labels", labelTicks > ticks / 5, labelTicks + "/" + ticks + " ticks, max " + maxLabels);
        check("labels never overlap or leave the screen", overlaps === 0, overlaps + " clashes");
        check("rows are " + cols + " cells wide", badWidth === 0, badWidth + " wrong");
        check("clean rows need no redraw", badDirty === 0, badDirty + " stale");

        console.info(failures === 0 ? "PASS" : "FAILED: " + failures);
        Qt.exit(failures === 0 ? 0 : 1);
    }
}
