# Installing neomycin

Two separate things live in this repo, and you can install either on its own:

| | What it is | Install |
|---|---|---|
| `dnamatrix` | the terminal program | [macOS](#macos-terminal-program) · [Linux](#linux-terminal-program) |
| **DNA Matrix.saver** | a real macOS screen saver | [below](#macos-screen-saver) |
| xscreensaver hack | the same rain as a Linux screen saver | [below](#linux-screen-saver) |

---

## macOS: terminal program

```bash
# 1. dependencies (skip any you already have)
brew install cmake ncurses

# 2. get the source
git clone https://github.com/michaelsedbon/neomycin.git
cd neomycin

# 3. build
cmake -S . -B build && cmake --build build

# 4. run
./build/dnamatrix
```

`q` quits. To be able to type `dnamatrix` from anywhere:

```bash
sudo cmake --install build          # /usr/local/bin/dnamatrix + man page
# or, without sudo:
ln -s "$PWD/build/dnamatrix" ~/.local/bin/dnamatrix
```

If the build cannot find ncurses, point cmake at Homebrew's copy:

```bash
cmake -S . -B build -DCURSES_INCLUDE_PATH="$(brew --prefix ncurses)/include" \
                    -DCURSES_LIBRARY="$(brew --prefix ncurses)/lib/libncursesw.dylib"
```

## Linux: terminal program

```bash
# Debian / Ubuntu
sudo apt install git cmake libncursesw5-dev
# Fedora
sudo dnf install git cmake ncurses-devel
# Arch
sudo pacman -S git cmake ncurses

git clone https://github.com/michaelsedbon/neomycin.git
cd neomycin
cmake -S . -B build && cmake --build build
./build/dnamatrix
sudo cmake --install build          # optional: dnamatrix and both screen saver wrappers in /usr/local/bin
```

---

## macOS: screen saver

A screen saver bundle cannot host a terminal, so the rain is reimplemented in
Swift in `saver/`. It is the same engine and the same motif table — the table
is generated from `dna_motifs.h` on every build, so the two can never drift
apart.

```bash
cd neomycin/saver
./build.sh install
```

That builds `DNA Matrix.saver`, signs it ad-hoc and copies it to
`~/Library/Screen Savers/`. Then:

1. **System Settings → Screen Saver**
   (it is a button in the **Wallpaper** pane on some versions — the Screen
   Saver pane is its own item in the sidebar on Sequoia and later)
2. scroll to **Other**
3. pick **DNA Matrix**

macOS runs one copy per connected display and starts it on idle, so
"fullscreen on every screen, automatically" is the system's job once it is
installed. To see it immediately without waiting for the idle timer:

```bash
open -a ScreenSaverEngine
```

Move the mouse to stop it. You can also assign a hot corner under
**System Settings → Desktop & Dock → Hot Corners → Start Screen Saver**.

### Changing the saver's settings

**System Settings → Screen Saver → DNA Matrix → Options…** — theme, speed,
text size, how often a sequence falls, how many at once, and whether they are
named. That is the reliable way, because the sheet runs inside the saver and
writes where the saver will read.

From the command line, use the helper rather than `defaults` directly:

```bash
saver/dnamatrix-config theme hanukkah
saver/dnamatrix-config framesPerSecond 8
saver/dnamatrix-config rows 40
saver/dnamatrix-config show      # what is set, in both places
saver/dnamatrix-config reset     # back to the defaults
```

A plain `defaults write com.sedbon.dnamatrix.saver ...` does **nothing** on
current macOS, wherever you point it. Screen savers run sandboxed, and
cfprefsd keeps serving the container's cached copy of the domain: writing
`~/Library/Preferences`, the container's own preferences, or even the
container's ByHost file — with cfprefsd killed in between — still leaves the
saver reading the value it had before. `dnamatrix-config` sidesteps
preferences altogether and writes a plist inside the saver's container,
which the sandbox can read. Using the Options sheet clears it again, so
whichever you touched last is the one in effect.

| Key | Default | Range | What it does |
|---|---|---|---|
| `theme` | `matrix` | any theme name, or `random` | colours; see the themes table in the README |
| `framesPerSecond` | 14 | 2–30 | scroll speed — lower is slower and easier to read |
| `rows` | 60 | 16–140 | rows of text on a full screen — fewer means bigger letters |
| `motifPercent` | 35 | 0–100 | chance a new strand carries a motif; `0` is pure DNA rain |
| `motifMax` | 3 | 0+ | most motifs on screen at once; `0` is no limit |
| `labels` | true | | draw the whiskered callout naming each motif |
| `variableColumnSpeed` | true | | strands fall at different speeds |

To see what is set, or to start over:

```bash
defaults read com.sedbon.dnamatrix.saver
defaults delete com.sedbon.dnamatrix.saver        # back to the defaults
```

### Uninstalling

```bash
rm -rf ~/Library/"Screen Savers"/"DNA Matrix.saver"
defaults delete com.sedbon.dnamatrix.saver
```

### If macOS will not show it

- The bundle must be in `~/Library/Screen Savers/` (that is what `build.sh
  install` does). `ls ~/Library/"Screen Savers"` should list it.
- Log out and back in, or `killall ScreenSaverEngine`, if the list is stale.
- It is ad-hoc signed for this machine, not notarised, because you built it
  yourself. `codesign -v ~/Library/"Screen Savers"/"DNA Matrix.saver"` should
  say *valid on disk*.

---

## Linux: screen saver

### X11, with xscreensaver

`linux/dnamatrix-xscreensaver` draws a terminal into the window xscreensaver
hands it and runs dnamatrix inside. xscreensaver handles every screen, the
idle timer and the unlock.

```bash
sudo cp linux/dnamatrix-xscreensaver /usr/local/bin/
```

Add to `~/.xscreensaver` under `programs:`

```
  "DNA Matrix"  dnamatrix-xscreensaver  \n\
```

then pick it in `xscreensaver-settings`. It needs a terminal that can draw
into a given window — `xterm -into` is used by default.

### Wayland, with swayidle

Wayland has no screensaver protocol, so `linux/dnamatrix-wayland` is what it
sounds like: one fullscreen terminal per output, killed when the idle period
ends. It does **not** lock the screen — pair it with a real locker.

```bash
swayidle \
  timeout 300 '/usr/local/bin/dnamatrix-wayland' \
  resume 'pkill -f "dnamatrix-wayland-instanc[e]"' \
  timeout 600 'swaylock -f'
```

Keep the `[e]` in the pattern: without it `pkill` also matches swayidle's own
command line and kills swayidle. Leave out swayidle's `-w`: the wrapper runs
until its windows close, and `-w` makes swayidle wait for it, so the resume
command never runs and the saver stays up after you come back.

It needs foot, alacritty or kitty (`sudo dnf install foot swayidle` on Fedora).
On KDE Plasma it finds the screens with `kscreen-doctor` and loads a small KWin
script while it runs, so each screen gets its own window. Set the font size
with `DNAMATRIX_FONT_SIZE`, and give one screen its own look with
`DNAMATRIX_ARGS_0`, `DNAMATRIX_ARGS_1`, ... (added after `DNAMATRIX_ARGS`).

To start it with every Plasma login, a systemd user unit
(`~/.config/systemd/user/dnamatrix-idle.service`):

```ini
[Unit]
Description=dnamatrix screensaver after 5 minutes idle
PartOf=graphical-session.target
After=graphical-session.target

[Service]
Environment=DNAMATRIX_FONT_SIZE=19
ExecStart=/usr/bin/swayidle timeout 300 '/usr/local/bin/dnamatrix-wayland' resume 'pkill -f "dnamatrix-wayland-instanc[e]"'
Restart=on-failure

[Install]
WantedBy=graphical-session.target
```

then `systemctl --user enable --now dnamatrix-idle.service`.

### KDE Plasma lock screen

When the screen is locked (Meta+L), Plasma's lock screen covers every window,
so the terminals above keep running unseen behind it. To have the rain on the
lock screen itself, install the Plasma wallpaper package in
`linux/plasma-wallpaper/` and make it the lock-screen wallpaper:

```bash
kpackagetool6 --type Plasma/Wallpaper --install linux/plasma-wallpaper/neomycin.dnamatrix
kwriteconfig6 --file kscreenlockerrc --group Greeter --key WallpaperPlugin neomycin.dnamatrix
```

The next lock shows it, one rain per screen, with the clock and password box
on top as usual. You can also pick **DNA Rain (dnamatrix)** under **System
Settings → Screen Locking → Appearance**, which shows its settings too.

To try it without locking anything, run the lock screen in test mode against
a copy of your settings. It closes itself after 30 seconds:

```bash
mkdir -p /tmp/dnarain-cfg
cp ~/.config/kdeglobals ~/.config/kscreenlockerrc /tmp/dnarain-cfg/
kwriteconfig6 --file /tmp/dnarain-cfg/kscreenlockerrc --group Greeter --key WallpaperPlugin neomycin.dnamatrix
XDG_CONFIG_HOME=/tmp/dnarain-cfg timeout 30 /usr/libexec/kscreenlocker_greet --testing
```

Check it is running: every time the lock screen starts, each screen logs one
line, e.g. `dnamatrix rain: 170x41 cells of 15.00x35 px`:

```bash
journalctl --user -b -g 'dnamatrix rain'
```

After changing the package, reinstall it with `--upgrade` in place of
`--install`. To go back to Plasma's slideshow and remove the package:

```bash
kwriteconfig6 --file kscreenlockerrc --group Greeter --key WallpaperPlugin org.kde.slideshow
kpackagetool6 --type Plasma/Wallpaper --remove neomycin.dnamatrix
```

The password box is drawn by Plasma, not by the wallpaper, so a broken
wallpaper leaves an empty background, not a locked-out screen. If the lock
screen ever stops responding, unlock it from another machine over ssh, or from
a text console (Ctrl+Alt+F3): `loginctl list-sessions`, then
`loginctl unlock-session <id>`.

More detail and the reasoning behind both: [SCREENSAVER.md](SCREENSAVER.md).

## Raining your own sequence

The saver can rain a plasmid of yours instead of the built-in parts. Either
open **Options** in System Settings and choose a FASTA or GenBank file, or:

```bash
cd saver
./dnamatrix-config plasmid ~/maps/my_construct.gb
./dnamatrix-config plasmid off      # back to the built-in parts
./dnamatrix-config show             # says which is in effect
```

The file is copied into the saver's container, because a sandboxed screen
saver cannot read a file from your Documents folder however it is pointed at
it. Re-pick the file after you edit the original. What lights up and gets
named is the file's own annotations.
