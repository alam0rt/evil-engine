# Records

Counts what happens in each stage: time (without pauses), deaths, jumps, bounces, hurts,
clayballs, enemies beaten, shots, secrets and distance. `records = 0` turns it off.

- `timer = 1` shows the time of the present visit while playing.
- A visit goes on through deaths, and ends when the stage is finished or given up. It is then
  added to the stage's totals.
- When a stage is finished, a page shows time, deaths, clayballs and enemies, and the best time and
  fewest deaths so far. Any button goes on; time stands still. `records_page = 0` leaves it out.
  Custom Game shows the best of each part, and the Hall of Records in the title menu all of them.
- The best ones are kept apart by the kind of game (Klassic, ReSkullpted, custom) and by what changes
  it: modern feel with its weight and double jump, better enemies, a changed stage
  (`EvilMod.rule`). If that changes on the way, or a cheat code is used, the visit only counts for
  the totals. Leaving for another level is not finishing.
- An official run is a stage finished with everything that changes the game as in the original,
  from its start to its end. The page says so, or what it was that counted against it: the
  first of a mod with a rule, the calm camera, a wider or farther view, a changed stage, or a
  code (also in an earlier stage of the same game). A custom game with everything off counts as
  Klassic. Custom Game has a clayball beside a level
  with all parts finished in official runs, a pale one if only some are. Runs from before this
  existed do not count.
- A finished stage can get three marks, which are kept with the best results of the same kind and
  shown on the page, in Custom Game and in the Hall of Records:
  - **No shots**: no bullet and no other weapon was used, deaths included. Only where there are enemies.
  - **Every enemy**: each enemy that the stage has was beaten at least once. Most of them come back, and those
    beaten before a death count too. Mines, hover robots, bosses and what a nest throws out are not asked for.
  - **Under par**: finished within a time that a good run needs, deaths included: a quarter more than the
    speedrun below, or worked out from the length of the way where that has none. Bosses and own maps have none.
- **Speedrun** is the time to beat, for 60 stages: that of a filmed Any% run of 2018 on the American disc, read
  off its video to a tenth of a second. That game takes 60 steps a second instead of 50 and does the same in each, so
  its times are turned into ours by steps: 40.7 seconds there are 48.9 here. Deaths are in it. Parts that it
  went past with the red warps have none. `tools/make_par.py` has the numbers and says how; it writes `pc/par.h`.
- Clayballs have no best: after a death they can be picked up again, and are counted again.
- After the results that follow the last level, a page shows the same for the whole game, with the
  score. It is an **Any%** game, or **100%** when all 60 Swirly Qs and all 4 of the 1970s icons were
  picked up (a new game goes past Skullmonkey Gate and its three), each in a stage that was then
  finished; the page says in how many parts something was left. The best 100% games are compared
  with each other, and stand above the others in the Hall of Records. (The original asks for 48
  Swirly Qs for its better ending.) The counts go along with the saved game, and what was played
  after saving and then lost counts too. Only a game played from its first level is kept and
  compared.
- It is in `skullmonkeys.records`, beside the settings, as text. It is written when a stage
  ends and when the game is closed, so a crash loses the present visit at most. A file of a
  later version is left alone.
- Not in demos, the menus and the pages with results. In tests only with `PORT_RECORDS=<file>`.
- It changes nothing in the game: it listens to `evil-engine/include/events.h`.
- In the levels with a vehicle only time, distance, deaths and pickups are counted.
