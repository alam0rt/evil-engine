# Evil mode

A box at New Game, under ReSkullpted, and a row at Custom Game:

- **No Ma Bird.** There are no checkpoints.
- **A death takes you to the first level**, with nothing in your pockets, however many lives there were. The saved game
  of that run is erased too, so there is no way back to a world that was reached before.
- A fall in a bonus room only ends the bonus, as always. The stage with Finn is one too: the game goes
  on to the next level.
- In a custom game a death leads to the first part of the level that was chosen.

The mode stays with the saved game. In the records it has a rule of its own, `evil`, so its results are only compared with
each other. Klassic has nothing of it.

`tools/check_evil.py PORT` tries it. `PORT_EVIL=1` turns it on in tests.
