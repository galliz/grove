<img src="docs/lake.gif" width="100%" alt="The moon above mountains and a lake with ripples, drawn with text characters">

# Grove

Quiet nature animations for the terminal. Start one and leave it running: Grove needs less than 1% of one
processor core.

<table>
  <tr>
    <td><img src="docs/fire.gif" alt="A campfire"></td>
    <td><img src="docs/aurora.gif" alt="Northern lights above a forest"></td>
  </tr>
  <tr>
    <td><img src="docs/storm.gif" alt="Lightning behind a rainy window"></td>
    <td><img src="docs/pond.gif" alt="Water lilies on a pond"></td>
  </tr>
</table>

## Get it

Grove is a single file for Linux, or for Windows with WSL. This downloads it:

```
curl -fLo ~/.local/bin/grove --create-dirs https://github.com/galliz/grove/releases/latest/download/grove-linux-x86_64
chmod +x ~/.local/bin/grove
```

If your shell does not find `grove` afterwards, open a new terminal, or add `~/.local/bin` to your `PATH`.

To build it yourself you need a C17 compiler and make. `make -j` and `make install` put it in the same place.
If the linker finds no static C library, use `make -j LDFLAGS=-s`.

## Use it

```
grove             choose a scene from a page of pictures
grove lake        play one scene
grove random      play any scene
```

<img src="docs/launcher.gif" width="640" alt="The launcher: sixteen tiles with a small picture of each scene">

Choose with the arrow keys or the mouse. Enter plays, Esc goes back and `q` quits.

The moon shows tonight's real phase. The last tile has settings for speed, activity, moon and eco mode, and
`grove --help` lists more options.

**Scenes:** fire, rain, storm, ocean, fireflies, night, aurora, snow, lake, clouds, pond, desert, cave, deep.

## More

- `gallery/index.html` shows every scene in a browser, offline.
- [How Grove works](docs/internals.md): the code, adding a scene, measurements.
- Licence: [MIT](LICENSE).
