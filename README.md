<div align="center">

<img src="docs/lake.gif" width="100%" alt="The moon above mountains and a lake with ripples, drawn with text characters">

# grove

**Quiet nature animations for the terminal**

[![Release](https://img.shields.io/github/v/release/galliz/grove?label=release&labelColor=161b22&color=3d6b8c)](https://github.com/galliz/grove/releases/latest)
[![Platform](https://img.shields.io/badge/runs_on-Linux_%7C_WSL-3d6b8c?labelColor=161b22)](#get-it)
[![Tests](https://github.com/galliz/grove/actions/workflows/tests.yml/badge.svg?branch=main)](https://github.com/galliz/grove/actions/workflows/tests.yml)
[![Licence](https://img.shields.io/badge/licence-MIT-3d6b8c?labelColor=161b22)](LICENSE)

[**Try it in your browser**](https://galliz.github.io/grove/) · [Get it](#get-it) · [Use it](#use-it) · [How it works](docs/internals.md)

<table>
  <tr>
    <td align="center"><img src="docs/fire.gif" alt="A campfire"><br><code>grove fire</code></td>
    <td align="center"><img src="docs/aurora.gif" alt="Northern lights above a forest"><br><code>grove aurora</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/storm.gif" alt="Lightning behind a rainy window"><br><code>grove storm</code></td>
    <td align="center"><img src="docs/pond.gif" alt="Water lilies on a pond"><br><code>grove pond</code></td>
  </tr>
</table>

</div>

Start one and leave it running: grove needs less than 1% of one processor core. The moon shows tonight's real
phase.

## Get it

Paste this into a Linux or WSL terminal:

```sh
curl -fLo ~/.local/bin/grove --create-dirs \
  https://github.com/galliz/grove/releases/latest/download/grove-linux-x86_64
chmod +x ~/.local/bin/grove
```

> [!TIP]
> If your shell does not find `grove`, open a new terminal, or add `~/.local/bin` to your `PATH`.

<details>
<summary><b>Or build it from source</b></summary>

<br>

You need git, make and a C17 compiler.

```sh
git clone https://github.com/galliz/grove
cd grove
make -j
make install
```

If the linker finds no static C library, use `make -j LDFLAGS=-s` instead of `make -j`.

</details>

## Use it

Choose a scene in the launcher, or start one by name.

### In the launcher

```sh
grove
```

<img src="docs/launcher.gif" width="640" alt="The launcher: sixteen tiles with a small picture of each scene">

| Key | Action |
|---|---|
| <kbd>←</kbd> <kbd>↑</kbd> <kbd>↓</kbd> <kbd>→</kbd> or mouse | choose a scene |
| <kbd>Enter</kbd> or click | play it |
| <kbd>Esc</kbd> or <kbd>Q</kbd> | back to the launcher; from there, quit |

The last tile has settings for speed, activity, moon and eco mode.

### By name

```sh
grove lake
```

The names are `fire`, `rain`, `storm`, `ocean`, `fireflies`, `night`, `aurora`, `snow`, `lake`, `clouds`, `pond`,
`desert`, `cave` and `deep`, or `random` for a surprise. <kbd>Esc</kbd> or <kbd>Q</kbd> ends the scene, and
`grove --help` lists more options.

## More

- `gallery/index.html` shows every scene in a browser, offline.
- [How grove works](docs/internals.md): the code, adding a scene, measurements.
- Licence: [MIT](LICENSE). The web page contains a part of the font Cascadia Mono, under the
  [SIL Open Font License](web/font-licence.txt).
