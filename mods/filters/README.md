# Filters

Another look for the whole picture. **F2** goes to the next one, or Options → Picture → FILTER (`filter` in the settings). Off by
default. Only the finished picture is changed, so the game plays the same, replays too, and it works in Klassic as well. The menu
lies over it and stays readable. Screenshots (F12) have the filter.

| | |
|---|---|
| TRUE COLOUR | the colours as a television of 1998 gave them back, worked out for the monitors of today, see below |
| VIVID | richer colours and a little more contrast; no hue is shifted |
| OLD TV | lines, a shadow mask, light that spreads, a slightly bent glass |
| ASCII | letters, each chosen by its shape for the six parts of its place, in the colours of the picture |
| TERMINAL | the same in green; what has another colour than its surroundings is lighter or darker, or it could not be told from them |
| POCKET | four greens and larger pixels; the same for its shades |
| COMIC | dots of four inks on paper, each at its own angle |

## True colour

The game's numbers were chosen in front of a picture tube, and a monitor of today shows them differently in two ways:

- **Brightness.** ITU-R BT.1886 describes a tube: light = a (v + b)^2.4, where b comes from how dark its black is. With a contrast
  of 200 to 1, a television in a lit room, dark places are lighter than the same numbers are now. Black itself stays black here.
- **Colour.** The three phosphors of an American studio monitor (SMPTE C) are not those of sRGB. The game was made in America, and
  the picture data of the European disc are the same.

Both are worked out in linear light. What nobody can know is how the makers' own monitors were set, so the contrast is an
assumption. VIVID, on the other hand, is a matter of taste; it works in Oklab, where hue and brightness stay put while colour grows.

## For a new one

Add it to `k_filters` in `pc/filters_pc.c`, with its text in `pc/looks.h`. Each is a program of its own, made when it is first chosen,
so one that is not used costs nothing. `PORT_FILTER=n` forces one in tests, where they are off otherwise.
