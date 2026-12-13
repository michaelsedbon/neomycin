# Neomycin

> *"Were you listening to me, Neo, or were you looking at the woman in the red dress?"*

`cmatrix`, but the rain is DNA. When a known synthetic-biology part lands complete and in
order in a falling strand, it lights up in its class colour and grows a whiskered callout
naming it — and you can follow it as it scrolls in and out of the screen.

![neomycin running as the macOS screen saver](docs/screenshot.png)

```
        A C T                     G A
        C G A                     C T
        G T A╮                    T G
        T C A│                    A C
        G A T├─ T7 promoter       G A
        A A C│                    T T
        T C G╯                    C G
        C G T                     A A
```

Ships as two things:

- **`dnamatrix`** — the terminal program, a fork of
  [cmatrix](https://github.com/abishekvashok/cmatrix). Everything upstream does still
  works, including plain cmatrix mode with `-N`.
- **DNA Matrix.saver** — a native macOS screen saver with its own renderer, because a
  `.saver` bundle cannot host a terminal. On Linux the terminal program is driven by
  [`linux/dnamatrix-xscreensaver`](linux/dnamatrix-xscreensaver) (X11) or
  [`linux/dnamatrix-wayland`](linux/dnamatrix-wayland) (swayidle) instead, which run it
  inside a terminal in the screensaver's window.
- **DNA Matrix.scr** — a native Windows screen saver in [`windows/`](windows/), built
  with the C# compiler that ships with Windows, so there is nothing to install.
  See [SCREENSAVER.md](SCREENSAVER.md).

Both read the same motif table: `saver/Sources/Motifs.swift` is generated from
[`dna_motifs.h`](dna_motifs.h) at every build, so the sequences cannot drift apart.

## Install

```bash
git clone https://github.com/michaelsedbon/neomycin.git
cd neomycin
cmake -S . -B build && cmake --build build
./build/dnamatrix
```

Needs cmake and a wide-character ncurses — `brew install cmake ncurses` on
macOS, `sudo apt install cmake libncursesw5-dev` on Debian/Ubuntu,
`sudo dnf install cmake ncurses-devel` on Fedora. `q` quits.

To put it on your lock screen as a real screen saver:

```bash
cd saver && ./build.sh install      # macOS: builds and installs the .saver
```

then **System Settings → Screen Saver → Other → DNA Matrix**. On Linux use
`linux/dnamatrix-xscreensaver` (X11) or `linux/dnamatrix-wayland` (swayidle). On
Windows, from PowerShell:

```powershell
.\windows\build.ps1 install       # builds DNA Matrix.scr and opens Screen Saver Settings
```

Step-by-step, including how to change the settings afterwards:
[INSTALL.md](INSTALL.md) and [SCREENSAVER.md](SCREENSAVER.md).

## Run

```bash
./build/dnamatrix -b                    # the default look, bold
./build/dnamatrix -d 35 -D 1 -u 9       # slow, one sequence at a time
./build/dnamatrix -d 80 -D 6            # dense, for a talk
./build/dnamatrix -T cyberpunk          # pick a colour theme
./build/dnamatrix -T random             # a different one every time
./build/dnamatrix -T list               # describe the themes
./build/dnamatrix -i                    # print the motif table and exit
./build/dnamatrix -N                    # plain cmatrix
```

## Themes

`-T <name>` sets the background, the rain, the bright leading base and the
motif-class accents. Press `t` while it runs to cycle through them.

| Theme | Looks like |
|---|---|
| `matrix` | green rain, one colour per motif class (default) |
| `mono` | white on black, accents in greys |
| `paper` | black on white, like a printed gel |
| `amber` | amber monochrome, 1970s terminal |
| `cyberpunk` | cyan rain, magenta heads, neon accents |
| `barbie` | hot pink on pale pink, hearts |
| `christmas` | red and green strands, gold heads, snowflakes |
| `hanukkah` | blue and white, candle gold, Hebrew letters and stars |
| `neon` | white rain, acid green heads, neon accents |
| `ice` | pale blues on deep navy, the odd snowflake |

![the ten themes](docs/themes.png)

Themes with two strand colours (`christmas`, `hanukkah`) alternate them
between neighbouring strands. Some themes also rain characters of their
own where no sequence is falling — `hanukkah` sends down whole strands of
Hebrew letters and Stars of David, `christmas` snowflakes and stars,
`barbie` hearts. They never land on a motif, so a labelled stretch still
reads as the sequence the label claims. A theme with fewer accents than there are
motif classes reuses them in order, so two classes can share a colour, but
neighbouring classes never do.

The screen saver takes the same themes — **System Settings → Screen Saver →
DNA Matrix → Options…**, or `saver/dnamatrix-config theme barbie`.

## Settings for the screen saver

**Options…** in System Settings has the lot: theme, speed, text size, how
often a strand carries a known sequence, how many names on screen at once,
whether to name them at all, whether strands fall at different speeds, and a
file picker for raining a sequence of your own.

The same from a terminal, which is handy for trying themes quickly:

```bash
cd saver
./dnamatrix-config theme christmas
./dnamatrix-config framesPerSecond 8     # 2-30, lower is slower
./dnamatrix-config rows 40               # 16-140, fewer means bigger text
./dnamatrix-config motifPercent 60
./dnamatrix-config motifMax 0            # 0 = no limit
./dnamatrix-config labels false
./dnamatrix-config plasmid ~/maps/x.gb   # or: plasmid off
./dnamatrix-config show                  # what is in effect
./dnamatrix-config reset                 # back to the Options sheet's values
```

Changes apply next time the saver starts. Whichever of the two you used last
is the one in effect — the Options sheet clears the command line's settings
when you press Done. A plain `defaults write` does **not** work, whatever
domain you aim it at; [INSTALL.md](INSTALL.md) explains why.

## What it does

- **The rain is bases.** A, C, G, T instead of random glyphs.
- **Motifs are injected, not pattern-matched.** When a strand is born it may be assigned a
  motif; it then emits that motif's bases in order as it falls, so what you read down the
  column really is the sequence.
- **You can follow a hit in and out of frame.** A run is highlighted once a few of its
  bases show and keeps its whiskers as it scrolls away. The label says what is off screen:
  `T7 promoter…` is still arriving from above, `…T7 promoter` is leaving below, and a bare
  `T7 promoter` means all of it is visible. A highlighted run is always a genuine
  consecutive stretch of that motif, so a label never overstates what is there.
- **Colour by class, not by part.** Orange promoters, gold RBSs, red terminators, pink
  operators, cyan reporters — see [MOTIFS.md](MOTIFS.md) for the palette.
- **Class-balanced picking.** A class is chosen before a motif, so the twenty restriction
  sites do not drown out the three RBSs.
- **`-k` never scrambles a motif**, because scrambling it would make the label a lie.
- **Callouts never overlap.** A label goes right of the strand, or left if there is no
  room, and is dropped entirely if another callout already owns those cells. The motif
  stays highlighted either way.

## Options

| Flag | Meaning |
|---|---|
| `-d 0..100` | Percent chance a strand carries a motif (default 35; `0` = pure DNA rain) |
| `-D n` | Most motifs on screen at once (default 3; `0` = no limit) |
| `-X` | Highlight motifs but draw no labels |
| `-P` | In-place rain (cmatrix's own default): characters never move |
| `-N` | Plain cmatrix: random glyphs, no DNA, no motifs |
| `-T name` | Colour theme, or `random`; `-T list` describes them |
| `-g file` | Rain a sequence of your own: FASTA or GenBank |
| `-i` | Print the motif table with colours and exit (with `-g`, the file's features) |

Live keys: `+`/`-` step the motif percentage, `]`/`[` move the on-screen cap, `t` cycles
themes, `0`–`9` set the speed, `p` pauses so you can read a label. All upstream flags and keys still apply
(`-b` bold, `-a` async, `-s` screensaver, `-u` delay, `-C` colour, `-r` rainbow, `-M`
message, `-L` lock, `-c` classic kana…). `-c`, `-l` and `-x` remap the character set, so
they turn the DNA layer off.

**dnamatrix scrolls by default** (upstream's `-o`), because that is the only mode where a
sequence and its whiskers actually travel down the screen. `-P` restores cmatrix's
in-place rain, where nothing moves and a motif sits still until the tail eats it.

## Rain your own plasmid

```bash
./build/dnamatrix -g examples/pBR322.gb
```

The rain becomes that sequence, falling 5' to 3', wrapping round the plasmid
for as long as you watch. What lights up and gets named is the file's own
annotations -- `/label`, `/gene`, `/product`, then `/note` -- so a map you
annotated in Geneious or SnapGene rains down with your own feature names on
it. Anything from the built-in table that also turns up in the sequence is
highlighted too, marked `motif table` rather than `the file`.

```bash
./build/dnamatrix -g examples/pBR322.gb -i   # what it found, where, from where
```

[`examples/pBR322.gb`](examples/pBR322.gb) is GenBank's own record for pBR322
(accession J01749), so there is something to try it on immediately. Point `-g`
at your own map for the real thing.

GenBank or FASTA, plain or `.fa`/`.gb`/`.gbk`. A FASTA has no annotations, so
only the built-in parts light up. `join(...)` and `complement(...)` spans are
flattened to their first..last extent, which is counted and reported by `-i`;
features under 4 bp are dropped, because one base is not enough to name
anything from. `-d` still sets how often a strand starts just before a
feature rather than anywhere, and `-D` still caps how many names are on
screen at once.

The screen saver does this too. Open **Options** in System Settings and pick
a file, or:

```bash
saver/dnamatrix-config plasmid ~/maps/my_construct.gb
saver/dnamatrix-config plasmid off          # back to the built-in parts
```

The file is **copied into the saver's container**, not linked: a screen saver
is sandboxed and cannot read your Documents folder, whatever path it is
given. Editing your original afterwards does not change what rains until you
pick it again.

The sequence is read once at startup and never written anywhere, and nothing
about it leaves the machine.

## ⚠ About the sequences

The 105 motifs were written from a language model's memory and are **not verified** against
any sequence database, vector map or publication. That is fine for a screen saver and is
not fine for a cloning design. [MOTIFS.md](MOTIFS.md) lists every entry with the source it
should be checked against, and flags the weakest ones. Do not copy a sequence out of here
into a construct without checking it.

## Adding your own parts

Add a row to `dna_motifs[]` in [`dna_motifs.h`](dna_motifs.h) and rebuild — both the
terminal program and the macOS saver pick it up:

```c
{ "my part",  "ACGTACGTAC",  CL_PROMOTER },
```

A/C/G/T only, and a motif is only chosen if it fits on screen with two rows to spare.

## Credits and licence

A fork of [cmatrix](https://github.com/abishekvashok/cmatrix) by Chris Allegretta and
Abishek V Ashok, which is where everything good about the rain comes from. Licensed under
the **GNU GPL v3 or later** — see [COPYING](COPYING). Upstream's own README is kept as
[README.cmatrix.md](README.cmatrix.md).

The DNA layer, the callouts and the macOS screen saver are additions by Michael Sedbon,
written with Claude Code, and are under the same licence.
