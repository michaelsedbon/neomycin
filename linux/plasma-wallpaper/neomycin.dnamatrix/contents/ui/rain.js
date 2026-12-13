// SPDX-License-Identifier: GPL-3.0-or-later
//
// The dnamatrix rain, ported from cmatrix.c so the lock screen shows what
// the terminal shows. It follows the program's defaults (-b -d 35 -D 3 -u 7):
// old-style scrolling (every strand moves down one row per tick), the
// built-in motif table, the "matrix" theme, and the callout labels.
//
// Names follow cmatrix.c so the two can be read side by side:
// spaces[], mq_id[], mq_pos[], maybe_queue_motif(), fill_cell(), the run
// scan that sets hl[], and the callout placement with cells_busy().
.pragma library
.import "motifs.js" as M

var BLANK = 32;   // ' ' (cmatrix uses ' ' and -1; they behave the same)
var AMP = 0;      // val 0: the white '&' that leads some strands
var BAR = 1;      // val 1: the '|' that follows it

// rand() % (randnum + 8) + randmin with the ASCII range 33..123: a strand
// ends on any tick where this lands above highnum (7 chances in 98).
var RANDMIN = 33;
var HIGHNUM = 123;
var RANDNUM = HIGHNUM - RANDMIN;

var BASES = "ACGT";

function randInt(n) {
    return Math.floor(Math.random() * n);
}

function blankCell() {
    return { v: BLANK, m: -1, p: 0 };
}

function escapeChar(ch) {
    if (ch === "&") return "&amp;";
    if (ch === "<") return "&lt;";
    if (ch === ">") return "&gt;";
    return ch;
}

// cols, lines: the terminal-sized grid. opt: motifRate (-d), motifMax (-D),
// labels (no -X).
function create(cols, lines, opt) {
    var e = {
        cols: cols,
        lines: lines,
        motifRate: opt.motifRate,
        motifMax: opt.motifMax,
        labels: opt.labels,
        grid: [],        // grid[j][i], rows 0..lines (row `lines` is off screen)
        spaces: [],
        mqId: [],
        mqPos: [],
        hl: [],          // hl[j][i]: motif highlighted in that cell, -1 = none
        prevHl: [],
        calloutsPrev: 0,
        callouts: [],    // runs found this tick
        placed: [],      // callouts that found room, ready to draw
        dirty: []        // screen rows whose look changed this tick
    };
    var i, j;
    for (j = 0; j < cols; j++) {
        e.mqId.push(-1);
        e.mqPos.push(0);
        e.spaces.push(0);
        e.grid.push(null);
        e.hl.push(null);
        e.prevHl.push(null);
    }
    // var_init(): empty columns, a blank sentinel on row 1, a random gap
    for (j = 0; j < cols; j += 2) {
        var col = [];
        for (i = 0; i <= lines; i++) {
            col.push(blankCell());
        }
        e.grid[j] = col;
        e.spaces[j] = randInt(lines) + 1;
        e.hl[j] = new Array(lines).fill(-1);
        e.prevHl[j] = new Array(lines).fill(-1);
    }
    for (i = 0; i < lines; i++) {
        e.dirty.push(true);
    }
    return e;
}

function motifLen(m) {
    return M.MOTIFS[m].seq.length;
}

// maybe_queue_motif(): a fresh strand may carry a motif
function maybeQueueMotif(e, j) {
    var k, n, m, c, tries, inflight = 0;

    e.mqId[j] = -1;   // a strand that restarts abandons any leftover motif
    if (e.motifRate <= 0) {
        return;
    }
    if (e.motifMax > 0) {
        for (k = 0; k < e.cols; k++) {
            if (e.mqId[k] >= 0) {
                inflight++;
            }
        }
        if (inflight + e.calloutsPrev >= e.motifMax) {
            return;
        }
    }
    if (randInt(100) >= e.motifRate) {
        return;
    }
    var maxlen = e.lines - 4;
    if (maxlen < 6) {
        return;
    }
    // A class first, then a motif in it, so 46 restriction sites do not
    // drown out the six RBSs. The whole motif has to fit on screen.
    for (tries = 0; tries < 24; tries++) {
        c = randInt(M.CLASS_COLOR.length);
        var fits = [];
        for (k = 0; k < M.MOTIFS.length; k++) {
            if (M.MOTIFS[k].cls === c && motifLen(k) <= maxlen) {
                fits.push(k);
            }
        }
        if (fits.length === 0) {
            continue;
        }
        m = fits[randInt(fits.length)];
        e.mqId[j] = m;
        e.mqPos[j] = 0;
        return;
    }
}

// fill_cell(): the next character of column j. Old-style scrolling pushes
// the first base emitted deepest, so a motif is emitted back to front and
// still reads 5' -> 3' down the screen.
function fillCell(e, j) {
    var m = e.mqId[j];
    if (m >= 0) {
        var seq = M.MOTIFS[m].seq;
        var p = seq.length - 1 - e.mqPos[j];
        if (++e.mqPos[j] >= seq.length) {
            e.mqId[j] = -1;
        }
        return { v: seq.charCodeAt(p), m: m, p: p };
    }
    return { v: BASES.charCodeAt(randInt(4)), m: -1, p: 0 };
}

// One step of one column: the old-style branch of cmatrix's main loop.
function stepColumn(e, j) {
    var col = e.grid[j];
    var above = col[0];          // becomes row 1 after the shift
    var random = randInt(RANDNUM + 8) + RANDMIN;
    var top;

    if (above.v === AMP) {
        top = { v: BAR, m: -1, p: 0 };
    } else if (above.v === BLANK) {
        if (e.spaces[j] > 0) {
            top = blankCell();
            e.spaces[j]--;
        } else {
            if (randInt(3) === 1) {
                top = { v: AMP, m: -1, p: 0 };
            } else {
                maybeQueueMotif(e, j);
                top = fillCell(e, j);
            }
            e.spaces[j] = randInt(e.lines) + 1;
        }
    } else if (random > HIGHNUM && above.v !== BAR && e.mqId[j] < 0) {
        top = blankCell();
        e.mqId[j] = -1;          // strand ended
    } else {
        top = fillCell(e, j);
    }
    col.pop();
    col.unshift(top);
}

// The run scan: highlight a motif once three bases of it are on screen,
// and offer a label once enough of it is visible.
function scanColumn(e, j) {
    var col = e.grid[j];
    var hl = e.hl[j];
    var z = e.lines - 1;
    var i = 0, k;

    hl.fill(-1);
    while (i <= z) {
        var m = col[i].m;
        if (m >= 0) {
            var st = i;
            var first = col[i].p;
            while (i + 1 <= z && col[i + 1].m === m && col[i + 1].p === col[i].p + 1) {
                i++;
            }
            var last = col[i].p;
            var vis = last - first + 1;
            var len = motifLen(m);
            var need = len < 3 ? len : 3;
            var labelNeed = len <= 8 ? len : 6;
            if (labelNeed < need) {
                labelNeed = need;
            }
            if (vis >= need) {
                for (k = st; k <= i; k++) {
                    hl[k] = m;
                }
                if (vis >= labelNeed && e.callouts.length < e.cols) {
                    e.callouts.push({
                        m: m, srow: st, erow: i, col: j,
                        clipTop: first > 0, clipBot: last < len - 1
                    });
                }
            }
        }
        i++;
    }
}

// Callout placement, as drawn after the rain: a bracket on the right of
// the strand, else on the left, only where every cell is still free.
function placeCallouts(e) {
    var busy = new Uint8Array(e.lines * e.cols);
    var out = [];

    function cellsBusy(r1, r2, c1, c2) {
        if (r1 < 0 || c1 < 0 || r2 > e.lines - 1 || c2 > e.cols - 2) {
            return true;
        }
        for (var r = r1; r <= r2; r++) {
            for (var c = c1; c <= c2; c++) {
                if (busy[r * e.cols + c]) {
                    return true;
                }
            }
        }
        return false;
    }
    function claim(r1, r2, c1, c2) {
        for (var r = Math.max(r1, 0); r <= r2 && r < e.lines; r++) {
            for (var c = Math.max(c1, 0); c <= c2 && c < e.cols; c++) {
                busy[r * e.cols + c] = 1;
            }
        }
    }

    for (var n = 0; n < e.callouts.length; n++) {
        var co = e.callouts[n];
        var name = M.MOTIFS[co.m].name;
        var nlen = name.length + (co.clipTop ? 1 : 0) + (co.clipBot ? 1 : 0);
        var mid = Math.floor((co.srow + co.erow) / 2);
        var right, bcol, tcol, lo, hi, placed = false;

        if (nlen > 64 - 12) {
            continue;
        }
        for (var r = 0; r < 2 && !placed; r++) {
            right = (r === 0);
            if (right) {
                bcol = co.col + 1;
                tcol = bcol + 3;
                lo = bcol;
                hi = tcol + nlen;
            } else {
                bcol = co.col - 1;
                tcol = bcol - 2 - nlen;
                lo = tcol - 1;
                hi = bcol;
            }
            if (!cellsBusy(co.srow, co.erow, bcol - 1, bcol + 1)
                && !cellsBusy(mid, mid, lo, hi)) {
                placed = true;
            }
        }
        if (!placed) {
            continue;   // highlighted, but no room for a label
        }
        claim(co.srow, co.erow, bcol - 1, bcol + 1);
        claim(mid, mid, lo, hi);

        var whisk = [];
        for (var row = co.srow; row <= co.erow && co.erow !== co.srow; row++) {
            if (row === co.srow) {
                whisk.push(co.clipTop ? "│" : (right ? "╮" : "╭"));
            } else if (row === co.erow) {
                whisk.push(co.clipBot ? "│" : (right ? "╯" : "╰"));
            } else {
                whisk.push("│");
            }
        }
        var lbl = " " + (co.clipTop ? "…" : "") + name + (co.clipBot ? "…" : "") + " ";
        out.push({
            color: M.CLASS_COLOR[M.MOTIFS[co.m].cls],
            bcol: bcol,
            srow: co.srow,
            whisker: whisk.join("\n"),
            mid: mid,
            // the branch and the padded name, as one run of cells
            textCol: right ? bcol : tcol - 1,
            text: right ? "├─" + lbl : lbl + "─┤"
        });
    }
    return out;
}

// One frame: every column steps (no -a, so all of them, every tick), then
// the runs are found and the labels placed. Marks the rows that look
// different from the row that sat above them last tick.
function tick(e) {
    var i, j;
    e.callouts = [];
    for (j = 0; j < e.cols; j += 2) {
        var t = e.prevHl[j];
        e.prevHl[j] = e.hl[j];
        e.hl[j] = t;
        stepColumn(e, j);
        scanColumn(e, j);
    }
    e.placed = e.labels ? placeCallouts(e) : [];
    e.calloutsPrev = e.callouts.length;

    // Row 0 is new. Any other row shows last tick's row above it, which
    // only looks different where a highlight switched on or off.
    e.dirty[0] = true;
    for (i = 1; i < e.lines; i++) {
        e.dirty[i] = false;
    }
    for (j = 0; j < e.cols; j += 2) {
        var now = e.hl[j], before = e.prevHl[j];
        for (i = 1; i < e.lines; i++) {
            if (now[i] !== before[i - 1]) {
                e.dirty[i] = true;
            }
        }
    }
}

function markAllDirty(e) {
    for (var i = 0; i < e.lines; i++) {
        e.dirty[i] = true;
    }
}

// Style of one cell, as cmatrix draws it with -b (bold = 1): motif bases
// in their class colour and bold, the '&' head white and bold, '|' bold,
// and among the bases only those with an even character code (T) bold.
function cellStyle(e, i, j) {
    var c = e.grid[j][i];
    var m = e.hl[j][i];
    if (m >= 0) {
        return { ch: String.fromCharCode(c.v), color: M.CLASS_COLOR[M.MOTIFS[m].cls], bold: true };
    }
    if (c.v === BLANK) {
        return null;
    }
    if (c.v === AMP) {
        return { ch: "&", color: M.HEAD, bold: true };
    }
    if (c.v === BAR) {
        return { ch: "|", color: M.RAIN, bold: true };
    }
    return { ch: String.fromCharCode(c.v), color: M.RAIN, bold: c.v % 2 === 0 };
}

// Screen row i as StyledText: runs of one style share a tag, blanks are
// &nbsp; so StyledText cannot fold them together.
function rowStyled(e, i) {
    var out = "";
    var runKey = null, runText = "", runStyle = null;

    function flush() {
        if (runKey === null) {
            return;
        }
        if (runStyle === null) {
            out += runText;
        } else {
            var t = runStyle.bold ? "<b>" + runText + "</b>" : runText;
            out += '<font color="' + runStyle.color + '">' + t + "</font>";
        }
        runKey = null;
        runText = "";
    }

    for (var j = 0; j < e.cols; j++) {
        var s = (j % 2 === 0) ? cellStyle(e, i, j) : null;
        var key = s === null ? "" : s.color + (s.bold ? "b" : "");
        if (key !== runKey) {
            flush();
            runKey = key;
            runStyle = s;
        }
        runText += s === null ? "&nbsp;" : escapeChar(s.ch);
    }
    flush();
    return out;
}
