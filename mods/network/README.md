# Network

NETWORK in the main menu: a lobby in the same network, as in the LAN games of old, or over the internet; chat; and watching
each other play. It needs `evil-net` beside the game ([net/peer](https://github.com/alam0rt/evil-engine/blob/main/net/peer/README.md)),
which is in the package, with the notices of the libraries in it (`evil-net-notices.txt`); `make net` builds it for one's own. The game starts it when the page is opened, not before. GO OFFLINE ends it, and so does closing the game.

- **In one network** a hosted lobby is found by the others. Nothing else is needed.
- **Elsewhere**: the host copies the invitation and sends it; the others copy it and choose JOIN BY INVITATION. It has the
  host's address in it. If the routers let nothing through, both need the same RELAY, which anybody can run.
- **Watching**: only who has set OTHERS MAY WATCH ME (`spectate = 1`, off at first) can be watched, and only by members of the
  same lobby. One sees the stage from its start, quickly up to the present, and the stages after it.
- **Mute**: left or right on a member. What they say and offer is not shown to you any more, also when they come back with another name,
  until the game ends. They do not hear of it. CHAT NO (`chat = 0`) shows nothing that anybody says.
- OTHERS MAY WATCH ME says how many do.
- **Sharing**: SHARE has your maps and your quickest runs, left and right; choose one, and the others see it below your name. It goes
  from your computer to those who take it. A map gets among their own maps, a run is shown, or raced with left or right. Only one at a time, and only
  while you are in the lobby.

## Ranked

RANKED on the page NETWORK: who was the quickest in each stage, and all stages together. It needs the address of a server, which anybody can
run ([net/server](https://github.com/alam0rt/evil-engine/blob/main/net/server/README.md)); none is set at first.

- The name in the tables is that of the page NETWORK. With SEND MY RUNS (`ranked = 1`, off at first) the quickest run of each stage goes there as soon as the stage is finished, and those from
  before too: the buttons, the settings of the mods, the version, and your name. One that could not be sent is sent later.
- **Only what is true gets a place.** The server plays each run again with the game itself. Until then it has none, and an earlier one stays.
- Only what was played under the same rules is compared. All together: 100 points for the quickest run of a stage, 50 for twice the time.
- SPEEDRUN, in the tables of Klassic, is the time to beat; [records](../records/README.md) says whose that is.
- Choose a run to watch it. Left or right: race it. Whenever you play its stage, until the game ends, that player runs beside you, pale.
  Play under the same rules, or it is not a fair race.
- What has been sent stays there when this is turned off again. Whoever runs the server can take it away.

It is another evil-net than that of the lobbies (`--ranks`), and runs are sent without the page NETWORK being open.
`ranked.txt` beside the settings says what the server has.

## How

What goes over the network is not the picture but a replay (`mods/replays`), line by line while it is played: the start of the
stage, and the buttons of each step. The other game plays the same again, some steps later. So the versions have to be the same;
the page says so when they are not. The one who is watched plays as always, and waits for nobody.

- `pc/net_link.c` starts evil-net and carries lines, without ever waiting. `pc/network_pc.c` is the page and what is said,
  `pc/share_pc.c` maps and runs for the others,
  `pc/ranks_pc.c` all about RANKED.
- All that comes from others was taken apart by evil-net first. Texts are cut to their room, and to the letters of the menu.
- The name, the relay and the server are in `network.txt`, the key by which others know this player in `network.key`, both beside the settings.
  Keep the key to yourself.

`tools/check_network.py` stands in for evil-net, and with `--net` two games watch each other through two real ones.
`tools/check_ranked.py` does the same with a real server and its checker.
Tests: `PORT_NET=<evil-net>`, `PORT_NETWORK=<folder>` for the files, `PORT_NET_TEST=host:<file>` or `watch:<file>`,
`map:<file>` or `run:<file>` to offer one, `take:<file>` to take it, `race:<file>` to race it.
