# Own files

Your own pictures, sounds and tiles instead of the disc's, from ordinary files. And mods that are nothing but such files.

    skullmonkeys --export my-folder            # all that is on your disc, as PNG and WAV
    skullmonkeys --export my-folder --from SLPS-01501      # or on another one in your library

Copy what you want to change from there into the folder `assets` beside the settings
(`~/.local/share/skullmonkeys/assets` on Linux), and change it. What is not there comes from the disc.

    assets/
        sprites/0B2084D0 SPR_KLAY_RUN_NORMAL/00.png, 01.png ...    one picture for each frame
        sounds/4210CE6A FX_....wav
        tiles/SCIE-1 8C02AB71.png                                  the tiles of a stage
        stages/SCIE-1.txt                                          a map from the level editor (only in mods, below)

The eight digits say what it is; the name after them is for you, and can be another one.

- **Sprites** show the change when you save the file, while the game runs. The rest counts from the next stage on.
- **A picture keeps its size.** The game goes by the frames' sizes, times and boxes, so nothing here changes how it plays.
  Clear is clear, about half opaque is see-through (as the game does it), more is solid.
- **Colours**: a sprite has 255, for all of its frames together. Tiles have those of the palette they use, in some stages 15.
  If there are too many, similar ones become one, and the log says so.
- **Sounds** are WAV, 8 or 16 bits. They are played at 11 or 22 kHz, as the disc's are. A level has room for some seconds more.
- **Tiles**: all discs have the same ones, so a sheet fits every disc, whatever language. The number in its name is made of
  them; a sheet for others (the menu's have words in them) is left out.

What is wrong with a file is in the log, and the disc's is used. `own_files = 0`, or "Own pictures and sounds" in the options,
switches all of it off; it is off in Klassic.

## Mods that are only files

A folder `mods/<name>/` beside the settings, with the same folders in it, is a mod. If two have the same thing, the later
name wins, and `assets` wins over all; the log says so. To share one, put its folder into a ZIP. Dropped on the window, it is
unpacked there. Only `.png`, `.wav`, `.txt` and `.md` come out of it, and it never writes over a mod that is there.

**Do not share what `--export` wrote.** That is the game's art. Share pictures that you made.

For tests: `PORT_ASSETS=folder` has another `assets` and `mods` in it, `PORT_DROP=file` drops a file, and
`tools/check_files.py` tries all of the above.
