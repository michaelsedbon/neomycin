/*
    cmatrix.c

    Copyright (C) 1999-2017 Chris Allegretta
    Copyright (C) 2017-Present Abishek V Ashok

    dnamatrix modifications (DNA rain, synbio motif detection, callouts):
    Copyright (C) 2026 Michael Sedbon

    This file is part of cmatrix.

    cmatrix is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    cmatrix is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with cmatrix. If not, see <http://www.gnu.org/licenses/>.

*/

#define NCURSES_WIDECHAR 1

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <locale.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifndef EXCLUDE_CONFIG_H
#include "config.h"
#endif

#ifdef HAVE_GETOPT_H
#include <getopt.h>
#endif

#ifdef HAVE_NCURSES_H
#include <ncurses.h>
#else
#ifdef _WIN32
#include <ncurses/curses.h>
#else
#include <curses.h>
#endif
#endif

#ifdef HAVE_SYS_IOCTL_H
#include <sys/ioctl.h>
#endif

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

#ifdef HAVE_TERMIOS_H
#include <termios.h>
#elif defined(HAVE_TERMIO_H)
#include <termio.h>
#endif

#ifdef __CYGWIN__
#define TIOCSTI 0x5412
#endif

#include "dna_motifs.h"
#include "dna_themes.h"
#include "dna_plasmid.h"

/* Matrix typedef */
typedef struct cmatrix {
    int val;
    bool is_head;
    short motif;  /* index into dna_motifs[], -1 if plain noise */
    short mpos;   /* position of this base within that motif     */
} cmatrix;

/* Global variables */
int console = 0;
int oldstyle = 1;   /* cells really shift down: the default here */
int xwindow = 0;
int lock = 0;
cmatrix **matrix = (cmatrix **) NULL;
int *length = NULL;  /* Length of cols in each line */
int *spaces = NULL;  /* Spaces left to fill */
int *updates = NULL; /* What does this do again? */

/* --- dnamatrix state ---------------------------------------------- */
int dna_mode = 1;       /* rain uses A/C/G/T                         */
int motifs_on = 1;      /* inject + highlight known motifs           */
int labels_on = 1;      /* draw the callout box next to a hit         */
int motif_rate = 35;    /* % chance a new strand carries a motif      */
int motif_max = 3;      /* most motifs on screen at once, 0 = no cap  */
int callouts_prev = 0;  /* complete motifs found in the last frame    */
int *mq_id = NULL;      /* motif queued for this column, -1 = none    */
int *mq_pos = NULL;     /* next base of that motif to emit            */
int *sym_col = NULL;    /* strand made of the theme's symbols, not DNA */
int *hl = NULL;         /* per-column: motif highlighted on this row  */
int motif_len[DNA_MOTIF_N];

/* --- plasmid mode -------------------------------------------------- */
int plasmid_on = 0;       /* -g: rain a sequence from a file           */
long *col_pos = NULL;     /* where in that sequence each strand is     */

/* In plasmid mode a "motif" is a feature of the loaded sequence, so
   everything downstream asks through these three instead of indexing
   the built-in table. */
static int mt_len(int m) {
    if (plasmid_on) {
        return (int) (plasmid_feat[m].end - plasmid_feat[m].start + 1);
    }
    return motif_len[m];
}
static int mt_cls(int m) {
    return plasmid_on ? plasmid_feat[m].cls : dna_motifs[m].cls;
}
static const char *mt_name(int m) {
    return plasmid_on ? plasmid_feat[m].name : dna_motifs[m].name;
}
int hl_pair[DNA_CLASS_N];

/* --- themes -------------------------------------------------------- */
/* Pairs 1-7 are cmatrix's (indexed by COLOR_*), 20-29 are the motif
   classes, so the theme's own three pairs start at 33. */
#define PAIR_RAIN     33
#define PAIR_RAIN_ALT 34
#define PAIR_HEAD     35
int theme_i = 0;          /* index into dna_themes                    */
int theme_random = 0;     /* -T random: pick one once rand is seeded  */
int theme_pairs_ok = 0;   /* the three pairs above were allocated     */
int theme_bg_set = 0;     /* theme paints its own background          */

/* One callout to draw after the rain, so nothing paints over it */
typedef struct {
    int m;        /* motif index   */
    int srow;     /* first screen row of the run */
    int erow;     /* last screen row             */
    int col;      /* column the run sits in      */
    int clip_top; /* sequence continues above the screen */
    int clip_bot; /* sequence continues below the screen */
} dna_callout;

dna_callout *callouts = NULL;
int callout_n = 0;

/* Cells a callout painted last frame. The rain only ever repaints even
   columns, so without this a label would leave ghosts behind. */
char *label_dirty = NULL;
/* Cells already claimed by a callout in the frame being built, so two
   callouts can never saw through each other. */
char *label_busy = NULL;

static int cells_busy(int r1, int r2, int c1, int c2) {
    int r, c;
    if (r1 < 0 || c1 < 0 || r2 > LINES - 1 || c2 > COLS - 2) {
        return 1;   /* off screen, or in the last column where a write
                       would trip the terminal's auto-margin */
    }
    for (r = r1; r <= r2; r++) {
        for (c = c1; c <= c2; c++) {
            if (label_busy[r * COLS + c]) {
                return 1;
            }
        }
    }
    return 0;
}

static void cells_claim(int r1, int r2, int c1, int c2) {
    int r, c;
    for (r = r1; r <= r2 && r < LINES; r++) {
        for (c = c1; c <= c2 && c < COLS; c++) {
            if (r >= 0 && c >= 0) {
                label_busy[r * COLS + c] = 1;
            }
        }
    }
}

static void mark_dirty(int row, int col, int w) {
    int c;
    for (c = col; c < col + w && c < COLS; c++) {
        if (row >= 0 && row < LINES && c >= 0) {
            label_dirty[row * COLS + c] = 1;
        }
    }
}

/* Draw a UTF-8 string and remember the cells it touched. w is its width
   in screen columns (not bytes). */
static void label_addstr(int row, int col, const char *s, int w) {
    move(row, col);
    addstr(s);
    mark_dirty(row, col, w);
}

static void wipe_labels(void) {
    int r, c;

    /* The blank has to carry the theme's pair: a plain space is drawn
       in pair 0, which on a light theme leaves a black hole wherever a
       label used to be. */
    if (theme_pairs_ok) {
        attron(COLOR_PAIR(PAIR_RAIN));
    }
    for (r = 0; r < LINES; r++) {
        for (c = 0; c < COLS; c++) {
            if (label_dirty[r * COLS + c]) {
                label_dirty[r * COLS + c] = 0;
                move(r, c);
                addch(' ');
            }
        }
    }
    if (theme_pairs_ok) {
        attroff(COLOR_PAIR(PAIR_RAIN));
    }
}

static int rand_base(void) {
    static const char bases[4] = {'A', 'C', 'G', 'T'};
    return bases[rand() % 4];
}

/* Write the next character of column j into cell c. Keeps the motif
   tags in step so a queued motif comes out as one contiguous run. */
static void fill_cell(cmatrix *c, int j, int randnum, int randmin) {
    if (plasmid_on && col_pos != NULL) {
        long p = col_pos[j];
        int f;

        if (p < 0) {
            p += plasmid_len;
        }
        if (p >= plasmid_len) {
            p -= plasmid_len;
        }
        c->val = (unsigned char) plasmid_seq[p];
        f = plasmid_at[p];
        c->motif = (short) f;
        c->mpos = (f >= 0) ? (short) (p - plasmid_feat[f].start) : 0;
        /* Scrolling shifts everything down a row per tick, so the base
           written first ends up deepest: walk backwards there and the
           sequence still reads 5' -> 3' down the screen. */
        col_pos[j] = oldstyle ? p - 1 : p + 1;
        return;
    }
    if (motifs_on && mq_id != NULL && mq_id[j] >= 0) {
        int m = mq_id[j];
        /* Old-style scrolling shifts every cell down one row per tick, so
           the base emitted first ends up deepest. Emit the motif back to
           front there, and it still reads 5' -> 3' down the screen. */
        int p = oldstyle ? motif_len[m] - 1 - mq_pos[j] : mq_pos[j];
        c->val = (unsigned char) dna_motifs[m].seq[p];
        c->motif = (short) m;
        c->mpos = (short) p;
        if (++mq_pos[j] >= motif_len[m]) {
            mq_id[j] = -1;
        }
        return;
    }
    c->motif = -1;
    c->mpos = 0;
    if (dna_mode) {
        const dna_theme *th = &dna_themes[theme_i];

        if (th->n_symbols > 0 && sym_col != NULL && sym_col[j]) {
            c->val = (int) th->symbols[rand() % th->n_symbols];
            return;
        }
        /* A theme may sprinkle its own characters through the bases. */
        if (th->n_symbols > 0 && th->symbol_rate > 0
            && (int) (rand() % 1000) < th->symbol_rate) {
            c->val = (int) th->symbols[rand() % th->n_symbols];
            return;
        }
        c->val = rand_base();
    } else {
        c->val = (int) rand() % randnum + randmin;
    }
}

static void clear_cell(cmatrix *c, int val) {
    c->val = val;
    c->motif = -1;
    c->mpos = 0;
}

/* Called when a column starts a fresh stream: maybe arm a motif.
   May lengthen the stream so the whole motif can be on screen at once. */
/* A theme with symbols can send down a whole strand of them where no
   sequence is falling -- Hebrew letters between the DNA, rather than the
   odd character sprinkled through it. Never over a motif: the labelled
   stretch has to stay readable as the sequence it claims to be. */
static void maybe_symbol_strand(int j) {
    const dna_theme *th = &dna_themes[theme_i];

    if (sym_col == NULL) {
        return;
    }
    sym_col[j] = 0;
    if (!dna_mode || th->n_symbols <= 0 || th->symbol_strand_rate <= 0) {
        return;
    }
    if (mq_id != NULL && mq_id[j] >= 0) {
        return;
    }
    if ((int) (rand() % 100) < th->symbol_strand_rate) {
        sym_col[j] = 1;
    }
}

/* Where a starting strand picks up the sequence. -d per cent of them
   start just past a feature, so the annotated parts come round more
   often than they would by chance; the rest land anywhere. */
static void plasmid_seed_column(int j) {
    long p;

    if (!plasmid_on || col_pos == NULL || plasmid_len <= 0) {
        return;
    }
    if (plasmid_feat_n > 0 && motif_rate > 0
        && (int) (rand() % 100) < motif_rate) {
        const dna_feature *f = &plasmid_feat[rand() % plasmid_feat_n];
        long lead = 2 + (long) (rand() % 6);

        p = oldstyle ? f->end + lead : f->start - lead;
    } else {
        p = (long) (rand() % plasmid_len);
    }
    while (p < 0) {
        p += plasmid_len;
    }
    col_pos[j] = p % plasmid_len;
}

static void maybe_queue_motif(int j) {
    int tries, m, c, k, n, maxlen, inflight = 0;

    if (plasmid_on) {
        plasmid_seed_column(j);
        return;
    }
    if (!motifs_on || !dna_mode || motif_rate <= 0) {
        return;
    }
    mq_id[j] = -1;  /* a strand that restarts abandons any leftover motif */

    /* Hold the number of motifs on screen at once down to motif_max:
       the ones still falling plus the complete ones the last frame found. */
    if (motif_max > 0) {
        for (k = 0; k <= COLS - 1; k++) {
            if (mq_id[k] >= 0) {
                inflight++;
            }
        }
        if (inflight + callouts_prev >= motif_max) {
            return;
        }
    }

    if ((int) (rand() % 100) >= motif_rate) {
        return;
    }

    maxlen = LINES - 4;
    if (maxlen < 6) {
        return;
    }

    /* Pick a class first, then a motif inside it, so the twenty
       restriction sites do not drown out the three RBSs. A motif only
       counts as "on screen" when all of it is visible, so it has to fit. */
    for (tries = 0; tries < 24; tries++) {
        c = (int) rand() % DNA_CLASS_N;
        n = 0;
        for (k = 0; k < DNA_MOTIF_N; k++) {
            if (dna_motifs[k].cls == c && motif_len[k] <= maxlen) {
                n++;
            }
        }
        if (n == 0) {
            continue;   /* nothing in this class fits this terminal */
        }
        n = (int) rand() % n;
        for (k = 0, m = -1; k < DNA_MOTIF_N; k++) {
            if (dna_motifs[k].cls == c && motif_len[k] <= maxlen && n-- == 0) {
                m = k;
                break;
            }
        }
        if (m < 0) {
            continue;
        }
        mq_id[j] = m;
        mq_pos[j] = 0;
        if (length[j] < motif_len[m] + 2) {
            length[j] = motif_len[m] + 2;
        }
        return;
    }
}
#ifndef _WIN32
volatile sig_atomic_t signal_status = 0; /* Indicates a caught signal */
#endif

int va_system(char *str, ...) {

    va_list ap;
    char buf[133];

    va_start(ap, str);
    vsnprintf(buf, sizeof(buf), str, ap);
    va_end(ap);
    return system(buf);
}

/* What we do when we're all set to exit */
void finish(void) {
    curs_set(1);
    clear();
    refresh();
    resetty();
    endwin();
    if (console) {
#ifdef HAVE_CONSOLECHARS
        va_system("consolechars -d");
#elif defined(HAVE_SETFONT)
        va_system("setfont");
#endif
    }
    exit(0);
}

/* What we do when we're all set to exit */
void c_die(char *msg, ...) {

    va_list ap;

    curs_set(1);
    clear();
    refresh();
    resetty();
    endwin();

    if (console) {
#ifdef HAVE_CONSOLECHARS
        va_system("consolechars -d");
#elif defined(HAVE_SETFONT)
        va_system("setfont");
#endif
    }

    va_start(ap, msg);
    vfprintf(stderr, msg, ap);
    va_end(ap);
    exit(0);
}

void usage(void) {
    printf(" Usage: dnamatrix -[abBcfhlsmVxkNXi] [-u delay] [-d percent] [-D count] [-C color] [-t tty] [-M message]\n");
    printf("\n DNA options:\n");
    printf(" -N: Plain cmatrix mode: random glyphs, no DNA and no motifs\n");
    printf(" -d percent (0 - 100, default 35): Chance that a falling strand carries a known motif (0 = never)\n");
    printf(" -D count (default 3): Most motifs allowed on screen at once (0 = no limit)\n");
    printf(" -X: Highlight motifs but draw no callout labels\n");
    printf(" -P: In-place rain (cmatrix's own default): characters never move, so motifs sit still\n");
    printf(" -i: List the motif table with colours and exit\n");
    printf("\n cmatrix options:\n");
    printf(" -a: Asynchronous scroll\n");
    printf(" -b: Bold characters on\n");
    printf(" -B: All bold characters (overrides -b)\n");
    printf(" -c: Use Japanese characters as seen in the original matrix. Requires appropriate fonts\n");
    printf(" -f: Force the linux $TERM type to be on\n");
    printf(" -l: Linux mode (uses matrix console font)\n");
    printf(" -L: Lock mode (can be closed from another terminal)\n");
    printf(" -o: Scrolling rain (now the default, kept for compatibility)\n");
    printf(" -h: Print usage and exit\n");
    printf(" -n: No bold characters (overrides -b and -B, default)\n");
    printf(" -s: \"Screensaver\" mode, exits on first keystroke\n");
    printf(" -x: X window mode, use if your xterm is using mtx.pcf\n");
    printf(" -V: Print version information and exit\n");
    printf(" -M [message]: Prints your message in the center of the screen. Overrides -L's default message.\n");
    printf(" -u delay (0 - 10, default 7): Screen update delay, higher is slower\n");
    printf(" -C [color]: Use this color for matrix (default green)\n");
    printf(" -r: rainbow mode\n");
    printf(" -m: lambda mode\n");
    printf(" -k: Characters change while scrolling. (Works without -o opt.)\n");
    printf(" -t [tty]: Set tty to use\n");
    printf(" -g [file]: Rain this FASTA or GenBank sequence instead of the\n");
    printf("            built-in parts. Its annotated features are what gets\n");
    printf("            highlighted and named, plus any built-in motif found\n");
    printf("            in it. -i then lists what was found.\n");
    printf(" -T [theme]: Colour theme: matrix (default), mono, paper, amber,\n");
    printf("             cyberpunk, barbie, christmas, hanukkah, neon, ice,\n");
    printf("             or random. -T list describes them.\n");
}

void version(void) {
    printf(" dnamatrix (CMatrix version %s, compiled %s, %s)\n",
        VERSION, __TIME__, __DATE__);
    printf(" Fork of cmatrix by Chris Allegretta / Abishek V Ashok\n");
    printf("Web: https://github.com/abishekvashok/cmatrix\n");
}

/* -i, with a sequence loaded: what was found in it */
void list_features(void) {
    int k, annotated = 0;

    for (k = 0; k < plasmid_feat_n; k++) {
        if (plasmid_feat[k].annotated) {
            annotated++;
        }
    }
    printf(" %s: %ld bp, %d features (%d from the file, %d matched against"
           " the built-in table)\n",
           plasmid_name[0] ? plasmid_name : "(unnamed)", plasmid_len,
           plasmid_feat_n, annotated, plasmid_feat_n - annotated);
    if (plasmid_joined > 0) {
        printf(" %d joined or complement locations were flattened to their"
               " first..last span.\n", plasmid_joined);
    }
    printf("\n %-38s %9s %7s  %s\n", "FEATURE", "AT", "LENGTH", "FROM");
    for (k = 0; k < plasmid_feat_n; k++) {
        const dna_feature *f = &plasmid_feat[k];

        printf(" \033[1;38;5;%dm%-38s\033[0m %9ld %7ld  %s\n",
               dna_palette[f->cls].fg256, f->name, f->start + 1,
               f->end - f->start + 1,
               f->annotated ? "the file" : "motif table");
    }
}

/* -T list: print the themes */
void list_themes(void) {
    int t;

    printf(" dnamatrix themes (-T name)\n\n");
    for (t = 0; t < DNA_THEME_N; t++) {
        printf("   %-10s %s\n", dna_themes[t].name, dna_themes[t].blurb);
    }
    printf("\n   random     pick one of the above at startup\n");
    printf("\n Press t while running to cycle through them.\n");
}

/* Allocate the colour pairs for the current theme. Safe to call again,
   which is what the t key does. */
void apply_theme(void) {
    const dna_theme *th = &dna_themes[theme_i];
    int wide = (COLORS >= 256);
    int bg   = wide ? th->bg       : th->bg8;
    int rain = wide ? th->rain     : th->rain8;
    int alt  = wide ? th->rain_alt : th->rain_alt8;
    int head = wide ? th->head     : th->head8;
    int pbg;    /* background to give every pair we allocate */
    int i;

    if (bg   >= COLORS) bg   = -1;
    if (alt  >= COLORS) alt  = -1;
    if (rain < 0 || rain >= COLORS) rain = COLOR_GREEN;
    if (head < 0 || head >= COLORS) head = COLOR_WHITE;

    /* Every pair carries the theme's background explicitly. The two
       tidier-looking alternatives both misbehave: a colour pair in the
       window background (bkgdset) makes ncurses drop the per-cell
       colours, so heads and motifs come out the colour of the rain, and
       assume_default_colors cannot be called a second time -- switching
       theme with the t key that way stops curses drawing at all. What
       this costs is the odd columns, which the rain never touches:
       theme_bg_set tells the draw loop to paint those itself. */
    pbg = bg;
    theme_bg_set = (bg >= 0);

    theme_pairs_ok = (PAIR_HEAD < COLOR_PAIRS);
    if (theme_pairs_ok) {
        init_pair(PAIR_RAIN, rain, pbg);
        init_pair(PAIR_RAIN_ALT, alt >= 0 ? alt : rain, pbg);
        init_pair(PAIR_HEAD, head, pbg);
    }

    /* Keep cmatrix's own pairs on the theme's background, so -C and
       rainbow mode still look right on a light theme. */
    for (i = 1; i < 8 && i < COLORS; i++) {
        if (init_pair(i, i, pbg) == ERR) {
            init_pair(i, i, COLOR_BLACK);
        }
    }

    /* Motif classes take the theme's accents in order and wrap around. */
    for (i = 0; i < DNA_CLASS_N; i++) {
        int pair = 20 + i;
        int fg = th->n_accents > 0
               ? (wide ? th->accents[i % th->n_accents]
                       : th->accents8[i % th->n_accents])
               : (wide ? dna_palette[i].fg256 : dna_palette[i].fg8);

        hl_pair[i] = pair;
        if (pair >= COLOR_PAIRS) {
            hl_pair[i] = COLOR_WHITE;   /* no room: degrade, don't crash */
            continue;
        }
        if (fg < 0 || fg >= COLORS) {
            fg = COLOR_WHITE;
        }
        if (init_pair(pair, fg, pbg) == ERR) {
            init_pair(pair, fg, COLOR_BLACK);
        }
    }

    clear();
}

/* -i: print the motif table, grouped by class, with ANSI colours */
void list_motifs(void) {
    int c, k;

    printf(" dnamatrix motif table (%d motifs, %d classes)\n", DNA_MOTIF_N, DNA_CLASS_N);
    printf(" Sequences are unverified — see MOTIFS.md before reusing them.\n");
    for (c = 0; c < DNA_CLASS_N; c++) {
        printf("\n \033[1;38;5;%dm%s\033[0m\n", dna_palette[c].fg256, dna_palette[c].label);
        for (k = 0; k < DNA_MOTIF_N; k++) {
            if (dna_motifs[k].cls != c) {
                continue;
            }
            printf("   \033[38;5;%dm%-22s %3d bp  %s\033[0m\n",
                   dna_palette[c].fg256, dna_motifs[k].name,
                   (int) strlen(dna_motifs[k].seq), dna_motifs[k].seq);
        }
    }
    printf("\n");
}


/* nmalloc from nano by Big Gaute */
void *nmalloc(size_t howmuch) {
    void *r;

    if (!(r = malloc(howmuch))) {
        c_die("CMatrix: malloc: out of memory!");
    }

    return r;
}

/* Initialize the global variables */
void var_init() {
    int i, j;

    if (matrix != NULL) {
        free(matrix[0]);
        free(matrix);
    }

    matrix = nmalloc(sizeof(cmatrix *) * (LINES + 1));
    matrix[0] = nmalloc(sizeof(cmatrix) * (LINES + 1) * COLS);
    for (i = 1; i <= LINES; i++) {
        matrix[i] = matrix[i - 1] + COLS;
    }

    if (length != NULL) {
        free(length);
    }
    length = nmalloc(COLS * sizeof(int));

    if (spaces != NULL) {
        free(spaces);
    }
    spaces = nmalloc(COLS* sizeof(int));

    if (updates != NULL) {
        free(updates);
    }
    updates = nmalloc(COLS * sizeof(int));

    if (mq_id != NULL) {
        free(mq_id);
    }
    mq_id = nmalloc(COLS * sizeof(int));

    if (mq_pos != NULL) {
        free(mq_pos);
    }
    mq_pos = nmalloc(COLS * sizeof(int));

    if (sym_col != NULL) {
        free(sym_col);
    }
    sym_col = nmalloc(COLS * sizeof(int));

    if (col_pos != NULL) {
        free(col_pos);
    }
    col_pos = nmalloc(COLS * sizeof(long));

    if (hl != NULL) {
        free(hl);
    }
    hl = nmalloc((LINES + 2) * sizeof(int));

    if (callouts != NULL) {
        free(callouts);
    }
    callouts = nmalloc((COLS + 2) * sizeof(dna_callout));

    if (label_dirty != NULL) {
        free(label_dirty);
    }
    label_dirty = nmalloc((LINES + 2) * (COLS + 2) * sizeof(char));
    memset(label_dirty, 0, (LINES + 2) * (COLS + 2) * sizeof(char));

    if (label_busy != NULL) {
        free(label_busy);
    }
    label_busy = nmalloc((LINES + 2) * (COLS + 2) * sizeof(char));
    memset(label_busy, 0, (LINES + 2) * (COLS + 2) * sizeof(char));

    /* Make the matrix */
    for (i = 0; i <= LINES; i++) {
        for (j = 0; j <= COLS - 1; j += 2) {
            matrix[i][j].val = -1;
            matrix[i][j].motif = -1;
            matrix[i][j].mpos = 0;
        }
    }

    for (j = 0; j <= COLS - 1; j++) {
        mq_id[j] = -1;
        mq_pos[j] = 0;
        sym_col[j] = 0;
        col_pos[j] = plasmid_len > 0 ? (long) (rand() % plasmid_len) : 0;
    }

    for (j = 0; j <= COLS - 1; j += 2) {
        /* Set up spaces[] array of how many spaces to skip */
        spaces[j] = (int) rand() % LINES + 1;

        /* And length of the stream */
        length[j] = (int) rand() % (LINES - 3) + 3;

        /* Sentinel value for creation of new objects */
        matrix[1][j].val = ' ';

        /* And set updates[] array for update speed. */
        updates[j] = (int) rand() % 3 + 1;
    }

}

#ifndef _WIN32
void sighandler(int s) {
    signal_status = s;
}
#endif

void resize_screen(void) {
#ifdef _WIN32
    BOOL result;
    HANDLE hStdHandle;
    CONSOLE_SCREEN_BUFFER_INFO csbiInfo;

    hStdHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hStdHandle == INVALID_HANDLE_VALUE)
        return;
#else
    char *tty;
    int fd = 0;
    int result = 0;
    struct winsize win;

    tty = ttyname(0);
    if (!tty) {
        return;
#endif
#ifdef _WIN32
    result = GetConsoleScreenBufferInfo(hStdHandle, &csbiInfo);
    if (!result)
        return;
    LINES = csbiInfo.dwSize.Y;
    COLS = csbiInfo.dwSize.X;
#else
    }
    fd = open(tty, O_RDWR);
    if (fd == -1) {
        return;
    }
    result = ioctl(fd, TIOCGWINSZ, &win);
    if (result == -1) {
        return;
    }

    COLS = win.ws_col;
    LINES = win.ws_row;
#endif

    if (LINES < 10) {
        LINES = 10;
    }
    if (COLS < 10) {
        COLS = 10;
    }

#ifdef HAVE_RESIZETERM
    resizeterm(LINES, COLS);
#ifdef HAVE_WRESIZE
    if (wresize(stdscr, LINES, COLS) == ERR) {
        c_die("Cannot resize window!");
    }
#endif /* HAVE_WRESIZE */
#endif /* HAVE_RESIZETERM */

    var_init();
    /* Do these because width may have changed... */
    clear();
    refresh();
}

int main(int argc, char *argv[]) {
    int i, y, z, optchr, keypress;
    int j = 0;
    int count = 0;
    int screensaver = 0;
    int asynch = 0;
    int bold = 0;
    int force = 0;
    int firstcoldone = 0;
    int random = 0;
    int update = 7;
    int highnum = 0;
    int mcolor = COLOR_GREEN;
    int color_set = 0;   /* -C was given, so leave the rain colour alone */
    int rainbow = 0;
    int lambda = 0;
    int randnum = 0;
    int randmin = 0;
    int pause = 0;
    int classic = 0;
    int changes = 0;
    char *msg = "";
    char *tty = NULL;

    srand((unsigned) time(NULL));
    if (theme_random) {
        theme_i = rand() % DNA_THEME_N;
    }
    setlocale(LC_ALL, "");
#ifdef _WIN32
    /* The Hebrew, the snowflakes and the Stars of David are written with
       addwstr, which gets translated to the console's code page on the way
       out. The default is not UTF-8, so without this they arrive as mush.
       Untested on real Windows: CI can build and parse there, but it has no
       console to watch the rain in. */
    SetConsoleOutputCP(CP_UTF8);
#endif

    /* Many thanks to morph- (morph@jmss.com) for this getopt patch */
    opterr = 0;
    while ((optchr = getopt(argc, argv, "abBcfhlLnroPsmxkVNXiM:u:d:D:C:t:T:g:")) != EOF) {
        switch (optchr) {
        case 'N':
            dna_mode = 0;
            motifs_on = 0;
            break;
        case 'X':
            labels_on = 0;
            break;
        case 'g': {
            char err[256] = "";

            if (!plasmid_load(optarg, 1, err, sizeof(err))) {
                fprintf(stderr, " %s\n", err);
                exit(1);
            }
            plasmid_on = 1;
            motifs_on = 1;
            dna_mode = 1;
            break;
        }
        case 'T': {
            int t, found = -1;

            if (!strcasecmp(optarg, "list")) {
                list_themes();
                exit(0);
            }
            if (!strcasecmp(optarg, "random")) {
                theme_random = 1;
                break;
            }
            for (t = 0; t < DNA_THEME_N; t++) {
                if (!strcasecmp(optarg, dna_themes[t].name)) {
                    found = t;
                }
            }
            if (found < 0) {
                c_die(" Unknown theme. Run with -T list to see them.\n");
            }
            theme_i = found;
            break;
        }
        case 'd':
            motif_rate = atoi(optarg);
            if (motif_rate < 0) {
                motif_rate = 0;
            }
            if (motif_rate > 100) {
                motif_rate = 100;
            }
            break;
        case 'D':
            motif_max = atoi(optarg);
            if (motif_max < 0) {
                motif_max = 0;
            }
            break;
        case 'i':
            if (plasmid_on) {
                list_features();
            } else {
                list_motifs();
            }
            exit(0);
        case 's':
            screensaver = 1;
            break;
        case 'a':
            asynch = 1;
            break;
        case 'b':
            if (bold != 2) {
                bold = 1;
            }
            break;
        case 'B':
            bold = 2;
            break;
        case 'C':
            color_set = 1;
            if (!strcasecmp(optarg, "green")) {
                mcolor = COLOR_GREEN;
            } else if (!strcasecmp(optarg, "red")) {
                mcolor = COLOR_RED;
            } else if (!strcasecmp(optarg, "blue")) {
                mcolor = COLOR_BLUE;
            } else if (!strcasecmp(optarg, "white")) {
                mcolor = COLOR_WHITE;
            } else if (!strcasecmp(optarg, "yellow")) {
                mcolor = COLOR_YELLOW;
            } else if (!strcasecmp(optarg, "cyan")) {
                mcolor = COLOR_CYAN;
            } else if (!strcasecmp(optarg, "magenta")) {
                mcolor = COLOR_MAGENTA;
            } else if (!strcasecmp(optarg, "black")) {
                mcolor = COLOR_BLACK;
            } else {
                c_die(" Invalid color selection\n Valid "
                       "colors are green, red, blue, "
                       "white, yellow, cyan, magenta " "and black.\n");
            }
            break;
        case 'c':
            classic = 1;
            dna_mode = 0;   /* kana and DNA bases are mutually exclusive */
            motifs_on = 0;
            break;
        case 'f':
            force = 1;
            break;
        case 'l':
            console = 1;
            break;
        case 'L':
            lock = 1;
            //if -M was used earlier, don't override it
            if (0 == strncmp(msg, "", 1)) {
                msg = "Computer locked.";
            }
            break;
        case 'M':
            msg = strdup(optarg);
            break;
        case 'n':
            bold = -1;
            break;
        case 'h':
        case '?':
            usage();
            exit(0);
        case 'o':
            oldstyle = 1;   /* already the default; kept for compatibility */
            break;
        case 'P':
            oldstyle = 0;   /* cmatrix's in-place rain: nothing moves */
            break;
        case 'u':
            update = atoi(optarg);
            break;
        case 'x':
            xwindow = 1;
            break;
        case 'V':
            version();
            exit(0);
        case 'r':
            rainbow = 1;
            break;
        case 'm':
            lambda = 1;
            break;
        case 'k':
            changes = 1;
            break;
        case 't':
            tty = optarg;
            break;
        }
    }

    /* Clear TERM variable on Windows */
#ifdef _WIN32
    _putenv_s("TERM", "");
#endif

    if (force && strcmp("linux", getenv("TERM"))) {
#ifdef _WIN32
        SetEnvironmentVariableW(L"TERM", L"linux");
#else
        /* setenv is much more safe to use than putenv */
        setenv("TERM", "linux", 1);
#endif
    }
    if (tty) {
        FILE *ftty = fopen(tty, "r+");
        if (!ftty) {
            fprintf(stderr, "cmatrix: error: '%s' couldn't be opened: %s.\n",
                    tty, strerror(errno));
            exit(EXIT_FAILURE);
        }
        SCREEN *ttyscr;
        ttyscr = newterm(NULL, ftty, ftty);
        if (ttyscr == NULL)
            exit(EXIT_FAILURE);
        set_term(ttyscr);
    } else
        initscr();
    savetty();
    nonl();
#ifdef _WIN32
    raw();
#else
    cbreak();
#endif
    noecho();
    timeout(0);
    leaveok(stdscr, TRUE);
    curs_set(0);
#ifndef _WIN32
    signal(SIGINT, sighandler);
    signal(SIGQUIT, sighandler);
    signal(SIGWINCH, sighandler);
    signal(SIGTSTP, sighandler);
#endif

if (console) {
#ifdef HAVE_CONSOLECHARS
        if (va_system("consolechars -f matrix") != 0) {
            c_die
                (" There was an error running consolechars. Please make sure the\n"
                 " consolechars program is in your $PATH.  Try running \"consolechars -f matrix\" by hand.\n");
        }
#elif defined(HAVE_SETFONT)
        if (va_system("setfont matrix") != 0) {
            c_die
                (" There was an error running setfont. Please make sure the\n"
                 " setfont program is in your $PATH.  Try running \"setfont matrix\" by hand.\n");
        }
#else
        c_die(" Unable to use both \"setfont\" and \"consolechars\".\n");
#endif
}
    if (has_colors()) {
        start_color();
        /* Add in colors, if available */
#ifdef HAVE_USE_DEFAULT_COLORS
        if (use_default_colors() != ERR) {
            init_pair(COLOR_BLACK, -1, -1);
            init_pair(COLOR_GREEN, COLOR_GREEN, -1);
            init_pair(COLOR_WHITE, COLOR_WHITE, -1);
            init_pair(COLOR_RED, COLOR_RED, -1);
            init_pair(COLOR_CYAN, COLOR_CYAN, -1);
            init_pair(COLOR_MAGENTA, COLOR_MAGENTA, -1);
            init_pair(COLOR_BLUE, COLOR_BLUE, -1);
            init_pair(COLOR_YELLOW, COLOR_YELLOW, -1);
        } else {
#else
        { /* Hack to deal the after effects of else in HAVE_USE_DEFAULT_COLOURS */
#endif
            init_pair(COLOR_BLACK, COLOR_BLACK, COLOR_BLACK);
            init_pair(COLOR_GREEN, COLOR_GREEN, COLOR_BLACK);
            init_pair(COLOR_WHITE, COLOR_WHITE, COLOR_BLACK);
            init_pair(COLOR_RED, COLOR_RED, COLOR_BLACK);
            init_pair(COLOR_CYAN, COLOR_CYAN, COLOR_BLACK);
            init_pair(COLOR_MAGENTA, COLOR_MAGENTA, COLOR_BLACK);
            init_pair(COLOR_BLUE, COLOR_BLUE, COLOR_BLACK);
            init_pair(COLOR_YELLOW, COLOR_YELLOW, COLOR_BLACK);
        }

        /* dnamatrix: the theme owns the rain, head and class colours */
        apply_theme();
        if (!color_set) {
            mcolor = theme_pairs_ok ? PAIR_RAIN : COLOR_GREEN;
        }
    } else {
        motifs_on = 0;  /* no colours, no point pretending */
    }

    for (i = 0; i < DNA_MOTIF_N; i++) {
        motif_len[i] = (int) strlen(dna_motifs[i].seq);
    }

    if (console || xwindow) {
        dna_mode = 0;   /* those modes remap the glyphs out from under us */
        motifs_on = 0;
    }

    /* Set up values for random number generation */
    if (classic) {
        /* Half-width kana characters. In the movie they are y-axis flipped, and
         * they appear alongside latin characters and numerals, but this is the
         * closest we can do with a standard unicode set and a single number
         * range */
        randmin = 0xff66;
        highnum = 0xff9d;
    } else if (console || xwindow) {
        randmin = 166;
        highnum = 217;
    } else {
        randmin = 33;
        highnum = 123;
    }
    randnum = highnum - randmin;

    var_init();

    while (1) {
#ifndef _WIN32
        /* Check for signals */
        if (signal_status == SIGINT || signal_status == SIGQUIT) {
            if (lock != 1)
                finish();
            /* exits */
        }
        if (signal_status == SIGWINCH) {
            resize_screen();
            signal_status = 0;
        }

        if (signal_status == SIGTSTP) {
            if (lock != 1)
                    finish();
        }
#endif

        count++;
        if (count > 4) {
            count = 1;
        }

        keypress = wgetch(stdscr);
#ifdef KEY_RESIZE
        /* resizeterm() queues KEY_RESIZE after a real size change. It is
         * not a keypress, so it must not end screensaver mode. */
        if (keypress == KEY_RESIZE) {
            keypress = ERR;
        }
#endif
        if (keypress != ERR) {
            if (screensaver == 1) {
#ifdef USE_TIOCSTI
                char *str = malloc(0);
                size_t str_len = 0;
                do {
                    str = realloc(str, str_len + 1);
                    str[str_len++] = keypress;
                } while ((keypress = wgetch(stdscr)) != ERR);
                size_t i;
                for (i = 0; i < str_len; i++)
                    ioctl(STDIN_FILENO, TIOCSTI, (char*)(str + i));
                free(str);
#endif
                finish();
            } else {
                switch (keypress) {
#ifdef _WIN32
                case 3: /* Ctrl-C. Fall through */
#endif
                case 'q':
                    if (lock != 1)
                        finish();
                    break;
                case 'a':
                    asynch = 1 - asynch;
                    break;
                case 'b':
                    bold = 1;
                    break;
                case 'B':
                    bold = 2;
                    break;
                case 'L':
                    lock = 1;
                    break;
                case 'n':
                    bold = 0;
                    break;
                case '0': /* Fall through */
                case '1': /* Fall through */
                case '2': /* Fall through */
                case '3': /* Fall through */
                case '4': /* Fall through */
                case '5': /* Fall through */
                case '6': /* Fall through */
                case '7': /* Fall through */
                case '8': /* Fall through */
                case '9':
                    update = keypress - 48;
                    break;
                case '!':
                    mcolor = COLOR_RED;
                    rainbow = 0;
                    break;
                case '@':
                    mcolor = COLOR_GREEN;
                    rainbow = 0;
                    break;
                case '#':
                    mcolor = COLOR_YELLOW;
                    rainbow = 0;
                    break;
                case '$':
                    mcolor = COLOR_BLUE;
                    rainbow = 0;
                    break;
                case '%':
                    mcolor = COLOR_MAGENTA;
                    rainbow = 0;
                    break;
                case 'r':
                     rainbow = 1;
                     break;
                case 'm':
                     lambda = !lambda;
                     break;
                case '^':
                    mcolor = COLOR_CYAN;
                    rainbow = 0;
                    break;
                case '&':
                    mcolor = COLOR_WHITE;
                    rainbow = 0;
                    break;
                case '+':
                case '=':
                    motif_rate += 5;
                    if (motif_rate > 100) {
                        motif_rate = 100;
                    }
                    break;
                case '-':
                case '_':
                    motif_rate -= 5;
                    if (motif_rate < 0) {
                        motif_rate = 0;
                    }
                    break;
                case 't':
                    theme_i = (theme_i + 1) % DNA_THEME_N;
                    apply_theme();
                    if (!color_set) {
                        mcolor = theme_pairs_ok ? PAIR_RAIN : COLOR_GREEN;
                    }
                    clear();
                    break;
                case ']':
                    motif_max++;
                    break;
                case '[':
                    if (motif_max > 0) {
                        motif_max--;
                    }
                    break;
                case 'p':
                case 'P':
                    pause = (pause == 0)?1:0;
                    break;

                }
            }
        }
        callout_n = 0;
        if (motifs_on && labels_on) {
            wipe_labels();
            memset(label_busy, 0, (LINES + 2) * (COLS + 2) * sizeof(char));
        }

        for (j = 0; j <= COLS - 1; j += 2) {
            if ((count > updates[j] || asynch == 0) && pause == 0) {

                /* I don't like old-style scrolling, yuck */
                if (oldstyle) {
                    for (i = LINES - 1; i >= 1; i--) {
                        matrix[i][j] = matrix[i - 1][j];
                    }
                    random = (int) rand() % (randnum + 8) + randmin;

                    if (matrix[1][j].val == 0) {
                        clear_cell(&matrix[0][j], 1);
                    } else if (matrix[1][j].val == ' '
                             || matrix[1][j].val == -1) {
                        if (spaces[j] > 0) {
                            clear_cell(&matrix[0][j], ' ');
                            spaces[j]--;
                        } else {

                            /* Random number to determine whether head of next column
                               of chars has a white 'head' on it. */

                            if (((int) rand() % 3) == 1) {
                                clear_cell(&matrix[0][j], 0);
                            } else {
                                maybe_queue_motif(j);
                        maybe_symbol_strand(j);
                                maybe_symbol_strand(j);
                                fill_cell(&matrix[0][j], j, randnum, randmin);
                            }
                            spaces[j] = (int) rand() % LINES + 1;
                        }
                    } else if (random > highnum && matrix[1][j].val != 1
                               && mq_id[j] < 0) {
                        clear_cell(&matrix[0][j], ' ');
                        mq_id[j] = -1;  /* strand ended mid-motif */
                    } else {
                        fill_cell(&matrix[0][j], j, randnum, randmin);
                    }

                } else { /* New style scrolling (default) */
                    if (matrix[0][j].val == -1 && matrix[1][j].val == ' '
                        && spaces[j] > 0) {
                        spaces[j]--;
                    } else if (matrix[0][j].val == -1
                        && matrix[1][j].val == ' ') {
                        length[j] = (int) rand() % (LINES - 3) + 3;
                        /* Row 0 is a staging row that is never drawn, so
                           fill it with noise first and only then arm the
                           motif: its first base must land on row 1. */
                        fill_cell(&matrix[0][j], j, randnum, randmin);
                        maybe_queue_motif(j);

                        spaces[j] = (int) rand() % LINES + 1;
                    }
                    i = 0;
                    y = 0;
                    firstcoldone = 0;
                    while (i <= LINES) {

                        /* Skip over spaces */
                        while (i <= LINES && (matrix[i][j].val == ' ' ||
                               matrix[i][j].val == -1)) {
                            i++;
                        }

                        if (i > LINES) {
                            break;
                        }

                        /* Go to the head of this column */
                        z = i;
                        y = 0;
                        while (i <= LINES && (matrix[i][j].val != ' ' &&
                               matrix[i][j].val != -1)) {
                            matrix[i][j].is_head = false;
                            if (changes && matrix[i][j].motif < 0) {
                                /* never scramble a motif: it would stop
                                   being the thing the label says it is */
                                if (rand() % 8 == 0)
                                    matrix[i][j].val = dna_mode ? rand_base()
                                        : (int) rand() % randnum + randmin;
                            }
                            i++;
                            y++;
                        }

                        if (i > LINES) {
                            clear_cell(&matrix[z][j], ' ');
                            continue;
                        }

                        fill_cell(&matrix[i][j], j, randnum, randmin);
                        matrix[i][j].is_head = true;

                        /* If we're at the top of the column and it's reached its
                           full length (about to start moving down), we do this
                           to get it moving.  This is also how we keep segments not
                           already growing from growing accidentally =>
                         */
                        if (y > length[j] || firstcoldone) {
                            clear_cell(&matrix[z][j], ' ');
                            matrix[0][j].val = -1;
                        }
                        firstcoldone = 1;
                        i++;
                    }
                }
            }
            /* A simple hack */
            if (!oldstyle) {
                y = 1;
                z = LINES;
            } else {
                y = 0;
                z = LINES - 1;
            }

            /* dnamatrix: find motif runs in this column. A run is a block
               of cells carrying the same motif with consecutive positions
               in it, so what is highlighted is always really that stretch
               of the sequence. A run that is cut off by the top or bottom
               of the screen is still shown and followed, and its label
               says so with an ellipsis on the side that continues. */
            if (motifs_on) {
                for (i = y; i <= z; i++) {
                    hl[i] = -1;
                }
                i = y;
                while (i <= z) {
                    int m = matrix[i][j].motif;
                    if (m >= 0) {
                        int st = i, k;
                        int first = matrix[i][j].mpos, last;
                        int vis, need, label_need;

                        while (i + 1 <= z && matrix[i + 1][j].motif == m
                               && matrix[i + 1][j].mpos == matrix[i][j].mpos + 1) {
                            i++;
                        }
                        last = matrix[i][j].mpos;
                        vis = last - first + 1;
                        need = (mt_len(m) < 3) ? mt_len(m) : 3;

                        /* A label is horizontal text in a vertical
                           picture, so it has to earn its place: a short
                           site gets one only when all of it is on
                           screen, and a long one needs a real stretch
                           visible. Colour is cheaper and starts at
                           three bases, so a run entering the screen
                           lights up before it is named. */
                        label_need = (mt_len(m) <= 8) ? mt_len(m) : 6;
                        if (label_need < need) {
                            label_need = need;
                        }

                        /* a base or two is just noise; wait for a few */
                        if (vis >= need) {
                            for (k = st; k <= i; k++) {
                                hl[k] = m;
                            }
                            if (vis >= label_need && callout_n < COLS
                                && !(plasmid_on && motif_max > 0
                                     && callout_n >= motif_max)) {
                                callouts[callout_n].m = m;
                                callouts[callout_n].srow = st - y;
                                callouts[callout_n].erow = i - y;
                                callouts[callout_n].col = j;
                                callouts[callout_n].clip_top = (first > 0);
                                callouts[callout_n].clip_bot =
                                    (last < mt_len(m) - 1);
                                callout_n++;
                            }
                        }
                    }
                    i++;
                }
            }

            for (i = y; i <= z; i++) {
                move(i - y, j);

                if (motifs_on && hl[i] >= 0) {
                    /* Highlighted motif base: palette colour, bold, and
                       it outranks the white leading character. */
                    int pr = hl_pair[mt_cls(hl[i])];
                    wchar_t char_array[2];
                    attron(COLOR_PAIR(pr));
                    attron(A_BOLD);
                    char_array[0] = matrix[i][j].val;
                    char_array[1] = 0;
                    addwstr(char_array);
                    attroff(A_BOLD);
                    attroff(COLOR_PAIR(pr));
                } else if (matrix[i][j].val == 0 || (matrix[i][j].is_head && !rainbow)) {
                    if (console || xwindow) {
                        attron(A_ALTCHARSET);
                    }
                    attron(COLOR_PAIR(theme_pairs_ok ? PAIR_HEAD : COLOR_WHITE));
                    if (bold) {
                        attron(A_BOLD);
                    }
                    if (matrix[i][j].val == 0) {
                        if (console || xwindow) {
                            addch(183);
                        } else {
                            addch('&');
                        }
                    } else if (matrix[i][j].val == -1) {
                        addch(' ');
                    } else {
                        addch(matrix[i][j].val);
                    }

                    attroff(COLOR_PAIR(theme_pairs_ok ? PAIR_HEAD : COLOR_WHITE));
                    if (bold) {
                        attroff(A_BOLD);
                    }
                    if (console || xwindow) {
                        attroff(A_ALTCHARSET);
                    }
                } else {
                    if (rainbow) {
                        int randomColor = rand() % 6;

                        switch (randomColor) {
                            case 0:
                                mcolor = COLOR_GREEN;
                                break;
                            case 1:
                                mcolor = COLOR_BLUE;
                                break;
                            case 2:
                                mcolor = COLOR_BLACK;
                                break;
                            case 3:
                                mcolor = COLOR_YELLOW;
                                break;
                            case 4:
                                mcolor = COLOR_CYAN;
                                break;
                            case 5:
                                mcolor = COLOR_MAGENTA;
                                break;
                       }
                    }
                    /* Themes with a second strand colour alternate it
                       between neighbouring strands. */
                    int rpair = mcolor;
                    if (!rainbow && !color_set && theme_pairs_ok
                        && dna_themes[theme_i].rain_alt >= 0
                        && ((j / 2) & 1)) {
                        rpair = PAIR_RAIN_ALT;
                    }
                    attron(COLOR_PAIR(rpair));
                    if (matrix[i][j].val == 1) {
                        if (bold) {
                            attron(A_BOLD);
                        }
                        addch('|');
                        if (bold) {
                            attroff(A_BOLD);
                        }
                    } else {
                        if (console || xwindow) {
                            attron(A_ALTCHARSET);
                        }
                        if (bold == 2 ||
                            (bold == 1 && matrix[i][j].val % 2 == 0)) {
                            attron(A_BOLD);
                        }
                        if (matrix[i][j].val == -1) {
                            addch(' ');
                        } else if (lambda && matrix[i][j].val != ' ') {
                            addstr("λ");
                        } else {
                            /* addch doesn't seem to work with unicode
                             * characters and there was no direct equivalent.
                             * So, construct a c-style string with the character
                             * and print that.
                             */
                            wchar_t char_array[2];
                            char_array[0] = matrix[i][j].val;
                            char_array[1] = 0;
                            addwstr(char_array);
                        }
                        if (bold == 2 ||
                            (bold == 1 && matrix[i][j].val % 2 == 0)) {
                            attroff(A_BOLD);
                        }
                        if (console || xwindow) {
                            attroff(A_ALTCHARSET);
                        }
                    }
                    attroff(COLOR_PAIR(rpair));
                }
            }
        }

        /* A theme with its own background has to paint the columns the
           rain never draws into, or a light theme comes out striped.
           Before the callouts, so a label can still be written over it. */
        if (theme_bg_set && theme_pairs_ok) {
            int br, bc;

            attron(COLOR_PAIR(PAIR_RAIN));
            for (br = 0; br < LINES; br++) {
                for (bc = 1; bc < COLS; bc += 2) {
                    mvaddch(br, bc, ' ');
                }
            }
            attroff(COLOR_PAIR(PAIR_RAIN));
        }

        /* dnamatrix: draw the callouts last so the rain cannot paint
           over a label we have already placed. */
        if (motifs_on && labels_on) {
            int c;
            for (c = 0; c < callout_n; c++) {
                dna_callout *co = &callouts[c];
                const char *name = mt_name(co->m);
                const char *pre = co->clip_top ? "…" : "";
                const char *post = co->clip_bot ? "…" : "";
                int pr = hl_pair[mt_cls(co->m)];
                int nlen = (int) strlen(name) + co->clip_top + co->clip_bot;
                int mid = (co->srow + co->erow) / 2;
                int right, bcol, tcol, lo, hi, r, placed = 0;
                char lbl[64];

                if (nlen > (int) sizeof(lbl) - 12) {
                    continue;
                }

                /* Try a bracket on the right of the strand, then on the
                   left. A side is only usable when every cell it needs is
                   still free, so callouts never cut through each other. */
                for (r = 0; r < 2 && !placed; r++) {
                    right = (r == 0);
                    if (right) {
                        bcol = co->col + 1;
                        tcol = bcol + 3;
                        lo = bcol;
                        hi = tcol + nlen;        /* one cell of air after */
                    } else {
                        bcol = co->col - 1;
                        tcol = bcol - 2 - nlen;
                        lo = tcol - 1;
                        hi = bcol;
                    }
                    if (!cells_busy(co->srow, co->erow, bcol - 1, bcol + 1)
                        && !cells_busy(mid, mid, lo, hi)) {
                        placed = 1;
                    }
                }
                if (!placed) {
                    continue;   /* highlight it, but no room for a label */
                }
                cells_claim(co->srow, co->erow, bcol - 1, bcol + 1);
                cells_claim(mid, mid, lo, hi);

                attron(COLOR_PAIR(pr));
                attron(A_BOLD);

                /* whiskers down the side of the run */
                for (r = co->srow; r <= co->erow; r++) {
                    if (co->erow == co->srow) {
                        break;
                    } else if (r == co->srow) {
                        label_addstr(r, bcol, co->clip_top ? "│"
                                     : (right ? "╮" : "╭"), 1);
                    } else if (r == co->erow) {
                        label_addstr(r, bcol, co->clip_bot ? "│"
                                     : (right ? "╯" : "╰"), 1);
                    } else {
                        label_addstr(r, bcol, "│", 1);
                    }
                }

                /* the branch and the name, padded so the rain does not
                   run straight into the text */
                snprintf(lbl, sizeof(lbl), " %s%s%s ", pre, name, post);
                if (right) {
                    label_addstr(mid, bcol, "├─", 2);
                    label_addstr(mid, bcol + 2, lbl, nlen + 2);
                } else {
                    label_addstr(mid, tcol - 1, lbl, nlen + 2);
                    label_addstr(mid, tcol + nlen + 1, "─┤", 2);
                }

                attroff(A_BOLD);
                attroff(COLOR_PAIR(pr));
            }
        }

        callouts_prev = callout_n;

        //check if -M and/or -L was used
        if (msg[0] != '\0') {
            //Add our message to the screen
            int msg_x = LINES/2;
            int msg_y = COLS/2 - strlen(msg)/2;
            int i = 0;

            //Add space before message
            move(msg_x-1, msg_y-2);
            for (i = 0; i < strlen(msg)+4; i++)
                addch(' ');

            //Write message
            move(msg_x, msg_y-2);
            addch(' ');
            addch(' ');
            addstr(msg);
            addch(' ');
            addch(' ');

            //Add space after message
            move(msg_x+1, msg_y-2);
            for (i = 0; i < strlen(msg)+4; i++)
                addch(' ');
        }

        napms(update * 10);
    }
    finish();
}
