# Running dnamatrix as a screensaver

Two different things, because the two platforms work differently:

| | macOS | Linux |
|---|---|---|
| What runs | `DNA Matrix.saver` — a native screensaver with its own renderer | the `dnamatrix` terminal program inside a terminal |
| All displays | yes, macOS creates one instance per screen | yes, xscreensaver does it |
| Starts on idle | yes, System Settings sets the delay | yes |
| Over the lock screen | yes | yes with xscreensaver |
| Quits on input | yes, any key or mouse movement | yes |

The sequences are the same on both: `saver/Sources/Motifs.swift` is **generated** from
`dna_motifs.h` by `saver/tools/gen_motifs.py`, which `build.sh` runs every time. Edit the
header, rebuild, and both the terminal program and the screensaver change together.

## macOS

```bash
cd saver
./build.sh install
```

Then open **System Settings → Screen Saver**, pick **DNA Matrix**, and set the idle
delay under **Lock Screen**. It appears on every connected display automatically.

The saver is ad-hoc signed by `build.sh`. If macOS refuses to load it, check
**System Settings → Privacy & Security** for a prompt to allow it, and make sure the
bundle is at `~/Library/Screen Savers/DNA Matrix.saver`.

Settings live in a defaults domain, so you can change them without rebuilding
(log out and back in, or reselect the saver, for them to take effect):

| Key | Default | What it does |
|---|---|---|
| `theme` | `matrix` | Colour theme, or `random`. Same names as the program's `-T` |
| `framesPerSecond` | 14 | Scroll speed. Lower is slower and easier to read (2–30) |
| `rows` | 60 | Rows of text to fit on screen — fewer rows means bigger characters (16–140) |
| `motifPercent` | 35 | Percent chance a strand carries a motif (0–100) |
| `motifMax` | 3 | Most motifs on screen at once; 0 removes the cap |
| `labels` | true | `false` highlights motifs but draws no callouts |
| `variableColumnSpeed` | true | `false` makes every column fall at the same rate |

```bash
saver/dnamatrix-config theme cyberpunk      # colours
saver/dnamatrix-config framesPerSecond 8    # slower
defaults write com.sedbon.dnamatrix.saver rows            -int 40   # bigger text
defaults write com.sedbon.dnamatrix.saver motifPercent    -int 60
defaults write com.sedbon.dnamatrix.saver motifMax        -int 5
defaults write com.sedbon.dnamatrix.saver labels          -bool NO
```

Read them back with `defaults read com.sedbon.dnamatrix.saver`, and undo one with
`defaults delete com.sedbon.dnamatrix.saver framesPerSecond`.

`saver/tools/main.swift` is an offscreen harness (`render_frames`) that renders the saver
to PNG frames without turning it on. Nothing builds it yet: neither `build.sh` nor CMake
has a rule for it.

## Linux — X11 with xscreensaver

```bash
sudo cp linux/dnamatrix-xscreensaver /usr/local/bin/
sudo cp build/dnamatrix /usr/local/bin/
```

Add it to the `programs:` list in `~/.xscreensaver`:

```
	"DNA Matrix"  dnamatrix-xscreensaver			\n\
```

Then `xscreensaver-settings` → pick it from the list. xscreensaver draws it on every
screen, starts it on idle and kills it on input, so there is nothing else to configure.
It works by drawing a terminal into the window xscreensaver provides
(`$XSCREENSAVER_WINDOW`) and running dnamatrix inside it — the look is the terminal's, so
set your preferred font size with `DNAMATRIX_FONT_SIZE` and options with `DNAMATRIX_ARGS`.

## Linux — Wayland

Wayland has no screensaver protocol, so this is honestly just "fullscreen terminals on a
timer", with no lock-screen integration:

```bash
sudo cp linux/dnamatrix-wayland /usr/local/bin/
swayidle \
    timeout 300 'dnamatrix-wayland' \
    resume      'pkill -f "dnamatrix-wayland-instanc[e]"'
```

Keep the `[e]`: it stops the pattern from matching swayidle's own command line, which
holds this resume string, so `pkill` closes the terminals and leaves swayidle running.
Leave out `-w`: it makes swayidle wait for the wrapper, which runs until its windows
close, so the resume command never runs.

Works on sway, Hyprland and KDE Plasma (one window per screen; on Plasma a KWin script
places them). `DNAMATRIX_FONT_SIZE` sets the letter size, and `DNAMATRIX_ARGS_0`,
`DNAMATRIX_ARGS_1`, ... give each screen its own flags, e.g. `DNAMATRIX_ARGS_1="-T ice"`.

Pair it with `swaylock` or `hyprlock` if you want the screen actually locked.

A step-by-step version of all of this, with troubleshooting: [INSTALL.md](INSTALL.md).
