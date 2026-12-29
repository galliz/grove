# Grove

Quiet nature animations for the terminal. Start one and leave it running.

It runs on Linux, and on Windows through WSL. All it takes to build is a C17 compiler and make:

```
git clone https://github.com/galliz/grove
cd grove
make -j
```

Then:

```
bin/grove              the launcher: pick a scene from a page of pictures
bin/grove lake         one scene, indefinitely
bin/grove random       a scene chosen at launch
bin/grove list         the names
```

Ctrl+C exits and restores the screen. Ctrl+Z suspends; `fg` resumes.

In the launcher, the arrow keys choose and Enter plays. A click does both, and a letter jumps to the next
scene that begins with it. Esc goes back: from a scene to the launcher, from there to the shell. `q` quits
from anywhere. The page fits itself to the window, down to a plain list of names when there is no room for
pictures. Options work here too: `bin/grove --eco` applies to whatever you pick.

The last tile opens the settings:

| Setting | Values | Effect |
|---|---|---|
| speed | slow, **normal** | slow is half the speed, in every scene |
| activity | less, **normal** | half the drops, sparks and flakes; other scenes calm down in their own way |
| moon | **live**, crescent, full | live shows tonight's phase, in ocean, lake, clouds and desert |
| eco mode | **off**, on | the same as `--eco`: never more than 12 frames per second |

They count only for scenes started from the launcher; `bin/grove lake` never looks at them. An option on the
command line comes before its setting. Changes are kept at once in `~/.config/grove/settings`, a short text
file, or below `$XDG_CONFIG_HOME` if that is set. Delete it to have everything back to normal.

Open `gallery/index.html` in a browser to preview every scene offline.

**Scenes:** fire, rain, storm, ocean, fireflies, night, aurora, snow, lake, clouds, pond, desert, cave, deep.

`aurora` is a corona: rays that meet overhead. It holds a shape for about a minute, then flows
into another: a crown, a star, a fan, a spiral, ruffled bands, an arch. Its colours change on
their own, slower rhythm. `bin/grove aurora --speed 5` shows the changes sooner.

`storm` is the rainy window of `rain` with a thunderstorm behind it. The clouds stay black until
lightning strikes, about every eight seconds: inside them, down to the ground, or far away.
All the while they drift and change shape, so each flash finds them a little different. It
flickers, but at normal speed never more than three times in one second.

In `deep`, each beat of a jellyfish throws the water under its bell down: particles there shoot
downward, slow, and drift back. Now and then a few bubbles rise from the ground.

The moon in ocean, lake, clouds and desert shows tonight's phase, worked out from the clock, in
the terminal and in the gallery page. The phase is the same everywhere on Earth, so the time zone
does not matter. Close to new moon it stays a thin crescent, so the scene keeps its light.

The land, the clouds and the water follow that moon. Slopes that face it are brighter than the ones
behind, and everything dims as it wanes. Its reflection lies below the lit side: to the left under a
waning moon, to the right under a waxing one, broad and bright when it is full. `--moon 0.25` or any
other phase shows what a different night looks like.

`bin/grove` is a static Linux x86-64 executable. It needs no packages, network or data files.
The settings file is the only thing it ever writes.
`make scenes` builds each scene on its own as `bin/grove-<scene>`.

## Options

| Option | Effect |
|---|---|
| `--eco` | never exceed 12 frames per second |
| `--fps N` | frame rate, 1–60, instead of the one each scene asks for (5–18); motion speed stays the same |
| `--speed X` | motion speed, 0.1–5 |
| `--intensity X` | amount of activity, 0.25–2 |
| `--seed N` | repeat a particular arrangement |
| `--moon X` | moon phase: 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter |
| `--colors 8\|16\|256` | palette size; detected by default |
| `--mono` | dim, normal and bold only |
| `--ascii` | plain ASCII only |
| `--sync` | mark every frame as one update, not only the large ones, if your terminal tears |
| `--frames N` | stop after N frames of fixed length; also works when piped |

`NO_COLOR`, `TERM=linux` and non-UTF-8 locales are respected automatically.

In Windows Terminal, the thin margin around the text keeps your profile's background
colour. Set the profile's padding to 0 for an unbroken picture.

## Building

A C17 compiler and make are enough. If the linker does not find a static C library, use `make LDFLAGS=-s`.

```
make -j                 bin/grove
make -j scenes          bin/grove-<scene>
make -j test            unit tests, scene properties, pseudo-terminal tests
make gallery            gallery/index.html, recorded from the renderer
make measure            CPU and memory of every scene
```

## How it works

- `src/core.c` has the canvas and two line rasterisers: a pen for curves and marching squares for
  shapes. Both choose glyphs from the slope and height of the line *inside* each cell, which is
  what makes slow movement look finer than the grid.
- `src/sky.c` has the moon and the outlined clouds that several scenes share. The moon picks
  letters by where their ink sits in the cell, so a `Y`, `d` or `P` can follow its curve; the edge
  of its dark side is a faint row of Braille dots in even steps.
  `tools/shapes.py` measured that table from Cascadia Mono and Consolas; it is only needed to
  measure another font.
- `src/glass.c` has the rainy window that `rain` and `storm` share, a small simulation with
  fixed steps.
- `src/scenes/storm.c` draws clouds as heaps of puffs, each with its own outline where no nearer
  puff hides it. The same puffs fill a volume in which light from the lightning channel spreads
  and is absorbed; that sets the brightness of every piece of line. It works this out once per
  stroke, just before it is needed.
- `src/scenes/` holds one file per scene. Nearly all are pure functions of time and seed, so
  resizing never loses progress and frame rate never changes speed.
- `src/output.c` compares each frame with what the terminal already shows and sends only the
  difference, normally in one write. A frame over 2 KB still reaches the terminal in pieces, so
  it is marked as one synchronized update; otherwise the terminal paints it two or three times.
- `src/launcher.c` has the page of tiles and reads the keys. Each picture exists once, in `src/tiles.inc`, 28 × 5
  characters with its subject in the middle; a smaller tile shows the middle of the same picture.
- `src/settings.c` has the settings, what each value means, and the file that keeps them.
- `src/main.c` handles options, signals, the terminal and the clock.

Every frame has a price in the terminal, however little changes in it, so each scene asks for no more
of them than its movement needs: 12 to 18 per second where things move, 8 for the slow light of `aurora`
and for `clouds`. `night` rests at 5 and goes to 15 when a meteor falls.

To add a scene, write a `Scene` in `src/scenes/`, list it in `src/registry.c` and `Makefile`, and draw its
tile in `src/tiles.inc`. The page is laid out for 16 tiles, so `plan()` in `src/launcher.c` needs a look then.

## Measurements

Taken on an Intel Core i9-10885H under WSL 2.

**Grove itself**, version 1.10.0, nine runs of 9 seconds per scene, user and kernel time together:

| Window | Goal | Lightest scene | Heaviest scene | Peak resident memory |
|---|---|---|---|---|
| 100 × 30 | under 1% of one core | night, 0.04% | fire, 0.48% | 1.2 MiB |
| 200 × 60 | under 2% of one core | night, 0.07% | fire, 0.99% | 1.4 MiB |

The memory goal was 5 MiB. The code of version 1.9.0 at the same frame rates, measured at the same
time, took 0.54% and 1.32% for fire. Over all scenes the new version needs 11% less in the small window
and 17% less in the large one. `make measure` repeats this for the version you have.

The figures follow the processor's clock. This machine sometimes throttles itself to well below its
nominal clock, and everything then takes two to three times as long.

The launcher takes no measurable processor time while it waits, and sends nothing to the terminal.
The scenes themselves have not changed since 1.10.0.

**The terminal** does its own work to draw the result, and more of it than Grove. For Windows Terminal
1.25 in a window of 100 × 30, from process cycle counts and Windows GPU counters:

| Scene | Frames per second | Processor, one core | Graphics |
|---|---|---|---|
| fire | 18 | 1.7% | 2.1% |
| rain | 18 | 1.4% | 1.9% |
| storm | 18 | 1.5% | 2.0% |
| ocean | 12 | 0.9% | 1.5% |
| fireflies | 18 | 1.4% | 2.2% |
| night | 5, 15 for a meteor | 0.5% | 0.7% |
| aurora | 8 | 0.8% | 1.1% |
| snow | 12 | 1.1% | 1.5% |
| lake | 12 | 0.9% | 1.6% |
| clouds | 8 | 0.9% | 1.0% |
| pond | 12 | 1.0% | 1.5% |
| desert | 14 | 1.1% | 1.7% |
| cave | 16 | 1.1% | 1.8% |
| deep | 14 | 1.2% | 1.5% |

Each figure is the mean of two samples of about two seconds, all from one run. Other runs on the same
day gave a third less processor time for the same scenes, so compare scenes with each other rather than
with another machine. At this size version 1.10.0 costs the terminal the same as 1.9.0 at equal rates.

In a window of 200 × 60 the scenes with large frames gain from being marked as one update, 1.9.0 → 1.10.0
in turns at the same frame rate:

| Scene | Processor, one core | Graphics |
|---|---|---|
| fire | 3.5% → 2.8% | 12.7% → 5.5% |
| rain | 4.1% → 3.0% | 13.0% → 5.2% |
| storm | 3.9% → 2.9% | 12.8% → 5.2% |
| snow | 2.5% → 1.9% | 7.3% → 3.3% |

The other scenes tested there (deep, ocean, pond, aurora, clouds, lake) showed no clear difference.
`--eco` lowers the cost of the scenes that run faster than 12 frames per second: fire, rain, storm,
fireflies, desert, cave and deep.

## Compatibility

Grove uses ordinary xterm sequences: alternate screen, cursor visibility, autowrap and 256 colours.
It has been run in Windows Terminal 1.25 through WSL 2 and, for the automated tests, in an emulated
terminal. Broad support across modern terminals (95%) is a goal. **It has not been measured.**

## Licence

MIT, see [LICENSE](LICENSE).
