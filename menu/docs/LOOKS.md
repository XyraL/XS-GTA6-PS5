# Film Looks

Ready looks for the picture of the game, under **Camera & HUD > Film Looks**. There are 20 of them, and everybody can make
more and share them as small text files.

- **Strength** is how much of a look you see.
- Hold the **touchpad** to see the picture without it. This also works on the pages with the sliders.
- **Change it** has all sliders and colours.
- **Save as my own look** makes a file with what you see now.

## Looks from others

1. Put the `.ini` files into `/data/xyralscripts/looks/` on the PS5, for example with FTP. Vexx makes the folder.
2. Open **Film Looks > My film looks** and choose one.

Your own looks are in the same folder. To get rid of one, delete its file there. Four examples to try are in
[looks](looks).

## What is in a file

Any text editor can change it. A line that is missing leaves that part of the picture as it is.

```ini
[look]
name = Rainy Sunday
author = XyraL
contrast = -12
saturation = 34
vignette = off
```

| Line | From | To | Changes nothing |
|---|---|---|---|
| `exposure`, `contrast`, `highlights`, `temperature`, `tint` | -100 | 100 | 0 |
| `shadows`, `saturation`, `gamma`, `lens_flare`, `bloom` | 0 | 100 | 50 |
| `sharpness`, `grain`, `aberration` | 0 | 100 | 0 |
| `red`, `green`, `blue`, `colour` | 0 | 200 | 100 |
| `vignette`, `dark_edges` | `off` | `on` | `on` |
| `filter` | | | no line |
| `filter_strength` | 0 | 100 | |

- `temperature` goes from cold to warm, and `tint` from green to pink.
- `colour = 0` is black and white.
- `vignette = off` and `dark_edges = off` take away the dark corners.
- `filter` is the name of a screen effect, as in **Screen Effects > All screen effects**.
- A line that starts with `;` or `#` is a note.
- Numbers that are too high or too low become the highest or lowest one. Vexx tells you how many lines it did not
  understand.
