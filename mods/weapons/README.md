# Weapons

The original has a button for each of the four special weapons: L1, L2, R1 and R2. Nothing says which
is which, and a wrong one is spent. With `choose_weapon = 1` (the default) one of them is chosen, and one
button uses it.

| | Keyboard | Pad |
|---|---|---|
| Shoot | Left Ctrl, L | Circle |
| Use the chosen one | F | Triangle; with another layout, the one of the four that does nothing else |
| The one before, the next | Q, E, the wheel | L1, R1 |
| Choose at once: Phoenix Hand, Phart Head, Universe Enema, Super Willie | 1 to 4 | |

- The first one he finds is chosen by itself. After that finding another does not change it, and when it is
  used up the next one that he has takes its place.
- Pressed in the air or on a pole, it is used when he stands again, if that is within two seconds and he is not hurt.
- The chosen one and how many there are slide into the lower left corner when a stage starts and when it is used.
  While choosing, and when he finds one, all four are shown, with the button over the chosen one. The
  pause menu is as it was.
- What they do, how many he can carry and one shot for each press stay as they are.

It is for the levels on foot. Klassic, the recorded demos and `choose_weapon = 0` have the original's buttons.

Everything goes through the buttons of the pad, so replays need nothing new: choosing at once uses two bits that
no pad of the time sent. What is chosen is in a byte of `PlayerState` that the original leaves empty, so saved
games have it too. `game/weapons.cc` shows the original's own counters in another place.

In tests it is off unless `PORT_WEAPONS=1` is set.
