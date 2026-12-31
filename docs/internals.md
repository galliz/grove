# How grove works

## The code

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
  characters with its subject in the middle; a smaller tile shows the middle of the same picture. All but the
  chosen one are drawn in a second set of colours, about 30% darker.
- `src/settings.c` has the settings, what each value means, and the file that keeps them.
- `src/main.c` handles options, signals, the terminal and the clock.
- `web/` has the [web page](https://galliz.github.io/grove/). It runs the same launcher and scenes, compiled to
  WebAssembly: `web.c` stands in for `main.c`, and `page.html` draws the cells on a canvas, as `output.c` does for
  a terminal. Only the settings are missing. The result is one file that loads nothing else.

Every frame has a price in the terminal, however little changes in it, so each scene asks for no more
of them than its movement needs: 12 to 18 per second where things move, 8 for the slow light of `aurora`
and for `clouds`. `night` rests at 5 and goes to 15 when a meteor falls.

To add a scene, write a `Scene` in `src/scenes/`, list it in `src/registry.c` and `Makefile`, and draw its
tile in `src/tiles.inc`. The page is laid out for 16 tiles, so `plan()` in `src/launcher.c` needs a look then.

## Building

```
make -j                 bin/grove
make -j scenes          bin/grove-<scene>, one program for each scene
make -j test            unit tests, scene properties, pseudo-terminal tests
make gallery            gallery/index.html, recorded from the renderer
make measure            CPU and memory of every scene
make web                bin/grove.html, the web page; needs Zig 0.17: make web ZIG=path/to/zig
```

`tools/loop.py` made the looping pictures in the README. GitHub builds and tests every change with an older
and a current GCC and with Clang, see `.github/workflows/tests.yml`. Once the tests pass, it also puts the web
page online from `main`. `tools/font.py` cut the page's font out of Cascadia Mono; it is only needed again if grove
uses a new character.

## The scenes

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

## Settings

They are kept in `~/.config/grove/settings`, a short text file, or below `$XDG_CONFIG_HOME` if that is set.
Delete it to have everything back to normal. It is the only thing grove ever writes. Only the launcher
reads it: `grove lake` never does, and an option on the command line comes before its setting.

## Measurements

Taken on an Intel Core i9-10885H under WSL 2.

**grove itself**, version 1.10.0, nine runs of 9 seconds per scene, user and kernel time together:

| Window | Goal | Lightest scene | Heaviest scene | Peak resident memory |
|---|---|---|---|---|
| 100 × 30 | under 1% of one core | night, 0.04% | fire, 0.48% | 1.2 MiB |
| 200 × 60 | under 2% of one core | night, 0.07% | fire, 0.99% | 1.4 MiB |

`make measure` repeats this for the version you have.

The figures follow the processor's clock. This machine sometimes throttles itself to well below its
nominal clock, and everything then takes two to three times as long.

The launcher takes no measurable processor time while it waits, and sends nothing to the terminal.
Of the scenes, only `desert`, `deep` and `fireflies` have changed since 1.10.0. The first two did not
become heavier. `fireflies` did in 1.15.0: a moving reed is drawn at five moments, so that it fades from
column to column. As the reeds only move in gusts, the scene stays lighter than `fire`: in one run of
50 seconds it took 0.24% of one core at 100 × 30 and 0.55% at 200 × 60, and `fire` 0.29% and 0.66%.

**The terminal** does its own work to draw the result, and more of it than grove. For Windows Terminal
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

The figures for fireflies were taken before its reeds changed in 1.15.0.
Each figure is the mean of two samples of about two seconds, all from one run. Other runs on the same
day gave a third less processor time for the same scenes, so compare scenes with each other rather than
with another machine.

`--eco` lowers the cost of the scenes that run faster than 12 frames per second: fire, rain, storm,
fireflies, desert, cave and deep.

## Compatibility

grove uses ordinary xterm sequences: alternate screen, cursor visibility, autowrap and 256 colours.
It has been run in Windows Terminal 1.25 through WSL 2 and, for the automated tests, in an emulated
terminal. Broad support across modern terminals (95%) is a goal. **It has not been measured.**

In Windows Terminal, the thin margin around the text keeps your profile's background colour. Set the
profile's padding to 0 for an unbroken picture.
