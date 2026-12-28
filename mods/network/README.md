# Network

NETWORK in the main menu: a lobby in the same network, as in the LAN games of old, or over the internet; chat; and watching
each other play. It needs `evil-net` beside the game ([net/peer](https://github.com/alam0rt/evil-engine/blob/main/net/peer/README.md)),
which is in the package; `make net` builds it for one's own. The game starts it when the page is opened, not before. GO OFFLINE ends it, and so does closing the game.

- **In one network** a hosted lobby is found by the others. Nothing else is needed.
- **Elsewhere**: the host copies the invitation and sends it; the others copy it and choose JOIN BY INVITATION. It has the
  host's address in it. If the routers let nothing through, both need the same RELAY, which anybody can run.
- **Watching**: only who has set OTHERS MAY WATCH ME (`spectate = 1`, off at first) can be watched, and only by members of the
  same lobby. One sees the stage from its start, quickly up to the present, and the stages after it.

## How

What goes over the network is not the picture but a replay (`mods/replays`), line by line while it is played: the start of the
stage, and the buttons of each step. The other game plays the same again, some steps later. So the versions have to be the same;
the page says so when they are not. The one who is watched plays as always, and waits for nobody.

- `pc/net_link.c` starts evil-net and carries lines, without ever waiting. `pc/network_pc.c` is the page and what is said.
- All that comes from others was taken apart by evil-net first. Texts are cut to their room, and to the letters of the menu.
- The name and the relay are in `network.txt`, the key by which others know this player in `network.key`, both beside the settings.
  Keep the key to yourself.

`tools/check_network.py` stands in for evil-net, and with `--net` two games watch each other through two real ones.
Tests: `PORT_NET=<evil-net>`, `PORT_NETWORK=<folder>` for the files, `PORT_NET_TEST=host:<file>` or `watch:<file>`.
