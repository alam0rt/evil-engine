# evil-net

Lobbies, chat, and watching each other play. Players' computers talk to each other directly:

- **In one network** nothing else is needed: whoever hosts a lobby is found by the others (mDNS), as in the LAN games of old.
- **Over the internet** two routers are usually between them. A relay, which anybody can run, helps both sides through; where that
  does not work, it passes everything on. It cannot read any of it. The host sends the others an invitation, a line of text.

The game starts this program when the player opens its network page, not before, and it ends with the game. It is a program of
its own so that nothing from the network is in the same memory as the game. The connections are [iroh](https://www.iroh.computer)'s:
QUIC, encrypted, and each player has a key by which the others know them.

    evil-net --key FILE [--relay ADDRESS] [--no-lan]
    evil-net --key FILE --ranks SERVER

## A relay

    cargo install iroh-relay --features server
    iroh-relay --help

For a name of your own with a certificate, see [its page](https://docs.rs/iroh-relay). To try one here: `iroh-relay --dev`,
and `--relay http://localhost:3340`. No other relay is ever used than the one that the player has set; without one, nothing leaves
the local network unless an invitation from elsewhere is used.

## What the others learn

- Who looks for lobbies announces in their own network that evil-net is there, with its public key and addresses.
- In a lobby all members get each other's names, version of the game, stage, and **IP addresses**. An invitation has the
  host's addresses: give it only to people who may know them.
- A map or run that a player offers is given to the members of the lobby who ask for it, by the player's own computer; of all other
  files nothing is ever sent, only what the player has chosen in the menu, as it was then.
- The game is only shown to members of the same lobby, only if the player allows it (off at first), and at most to 8 at once.

What comes from others is taken apart here: lines have a greatest length and only plain letters, names and texts are as
long as they may be, and a run is only passed on to the game line by line if [evil-run](../run/src/lib.rs) understands it. Who is too slow, says
too much (ten lines in five seconds) or sends anything else is let go. The host is believed about who is in the lobby.

## Ranked runs

With `--ranks` it has nothing to do with lobbies: it only talks with an [evil-server](https://github.com/alam0rt/evil-engine/blob/main/net/server/README.md), whose address the player has set.
It signs a run with the player's key and sends it, and asks for the tables. It believes the server no more than a player.

| The game says | This program answers |
|---|---|
| (it starts) | `ready`, or `no WHY` and it ends |
| `name NAME` | |
| `send FILE` | `sent FILE`; `known FILE`: there is one as quick; `later WHY`: to be tried again; `refused WHY`; `stop WHY`: nor will any other be taken, the name is somebody else's, say |
| `board LEVEL STAGE RULES`, `ranked RULES` | `table`, the server's lines, `done`; or `no WHY` |
| `fetch ID FILE` | `fetched`, or `no WHY` |

## Lines between the game and this program

One command or event in each line. `N` is a member's number, 0 the host; `ALLOWS` is 0 or 1; `LEVEL STAGE` is 0 0 when they play none.

| The game says | |
|---|---|
| `name NAME`, `version V`, `allow 0\|1` | who one is, the game's version, and if the others may watch |
| `host [TITLE]` | opens a lobby |
| `join ID` or `join INVITATION` | one that was found, or one from elsewhere |
| `leave`, `say TEXT` | |
| `watch N`, `unwatch` | |
| `mute N 0\|1` | nothing that this member says or offers is told any more, also when they come back under another name. They are not told |
| `offer map\|run PATH<tab>TITLE`, `offer` | a file for the others, in place of the one before; nothing any more. At most 4 MB for a map, 1 MB for a run |
| `fetch N PATH` | what that member offers, into this file |
| `begin`, `run LINE`, `end` | the stage that is played here: the lines of a replay (`mods/replays`), as soon as they are known |

| This program says | |
|---|---|
| `ready ID` | first of all |
| `online`, or `no the relay does not answer` | with `--relay` |
| `found ID MEMBERS TITLE`, `gone ID` | lobbies in this network |
| `lobby N TITLE` | one is in it now, as N |
| `invite INVITATION` | of one's own lobby; a new one when the addresses change |
| `member N ALLOWS LEVEL STAGE VERSION NAME`, `left N` | also when something about a member has changed |
| `chat N TEXT` | |
| `muted N 0\|1` | also after `member`, of one who was muted before |
| `watched N` | so many watch now |
| `offer N map\|run BYTES TITLE`, `offer N -` | what a member offers, also oneself; nothing any more |
| `fetched` | the file is there, whole. A run is one that evil-run understands. Of a map only that it is text: the game reads it as one from a stranger |
| `alone` | in no lobby any more |
| `begin`, `run LINE`, `end`, `unwatched` | what the member who is watched plays, from the start of the stage on |
| `no WHY` | something did not work, in words for the player |

## Working on it

`cargo test` here plays whole lobbies in one process, without calling into the network. The three parts share one workspace, `net/`:
`run` (reads runs from strangers), `server` (keeps runs, [README](https://github.com/alam0rt/evil-engine/blob/main/net/server/README.md)) and this one.
