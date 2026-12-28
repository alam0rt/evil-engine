# Server

Shares runs between players: each can send the quickest one of a stage, see who was how quick, and fetch a run to
watch it. A run gets a place once the game itself has played it again to the same end. In the game this is the page RANKED.

    cargo build --release           # Rust 1.85 or later, a C compiler for SQLite
    cargo test
    target/release/evil-server --data evil-server.db serve

It has one file with data (SQLite) and listens at `127.0.0.1:8026`. Without arguments it says what else it can do.

## The pages

`http://127.0.0.1:8026/` in a browser shows the same tables: the players, the newest runs, the best of each stage beside the time of a
filmed speedrun, and a page for each stage and player. They renew themselves every half minute. There is no script in them, they load nothing
from elsewhere and hold none of the game's art, and the browser is told to refuse all of that (`Content-Security-Policy`).

## On the internet

It speaks plain HTTP and is meant to stand behind a server that does TLS, such as Caddy, which gets
the certificate by itself:

    runs.example.org {
        reverse_proxy 127.0.0.1:8026
    }

Then start it with `--proxy`, so that it goes by the address that Caddy adds. Never use `--proxy` without a proxy before it:
anybody could then say to be anybody. `evil-server.service` is a unit for systemd that leaves it nothing but its own folder.

## What it knows of a player

A public key and a name. The game makes the key pair, and there are no accounts, passwords or mail addresses.
Each run is signed (Ed25519), so nobody can send in another's name, not even with a copy of all that the server
has. Who loses the key loses the name. A run holds the buttons, the settings of the mods and the version of the game: nothing
of the computer, and nothing of the disc. Addresses are only in memory, for how often one may ask, and in no log of this program.

## What it does not trust

- A run is read line by line, and refused if anything is not as the game writes it (`src/run.rs`). At most 1 MB.
- One address can send 30 at once and then two a minute, and ask 120 times and then twice a second.
- At most 500 runs of a player, 2 GB in all (`--most-mb`), 64 requests at a time, 20 seconds for sending.
- There is no page or password to look after it. That is done on the computer itself: `remove RUN`, `block NAME`, and `forget NAME`
  for a player who asks to be taken away, with all their runs.

**Is a run true?** `check` plays those that wait with the game itself, which needs a disc:

    evil-server --data evil-server.db check ./skullmonkeys --disc disc.iso --stay

It can be another program at another time; until then a run is "waiting" and has no place, and an earlier true one of the same player stays. One that comes out otherwise is not shown any
more. If another version made it, it is "other" and tried again when `check` starts next. "True" is a run that the game plays to the
same end, in which the stage is finished, under the rules that it says. It does not show that a person played it, or what
Klaymen had earned when it began. The game is a C program that reads what a stranger sent, so let `check` run as a user of its own. It needs no screen.

## What the game asks

Text, a line for each thing. Errors are a line too.

| | |
|---|---|
| `GET /v1/health` | `evil-server 1` |
| `GET /v1/board/LEVEL/STAGE/RULES` | `board COUNT`, then for each of the best 100 `run PLACE STEPS CHECKED SENT ID NAME`. PLACE: 0 as long as CHECKED is not `true` but `waiting` or `other`, and these come last; SENT: seconds since 1970; 50 steps are a second |
| `GET /v1/ranked/RULES` | all stages together: `ranked COUNT`, then `player PLACE POINTS STAGES NAME` for the best 100. The quickest true run of a stage is 100 points, one that took twice as long 50 |
| `GET /v1/runs/ID` | the run |
| `POST /v1/runs` | the run as body: 201 = kept, 200 = there is one as quick |
| `DELETE /v1/runs/ID` | one's own |

ID is the SHA-256 of the run. RULES is what the records of the game are kept under, such as `klassic`. The last two need the headers
`X-Evil-Key` (the public key, 64 hex digits) and `X-Evil-Signature` (128), and `POST` also `X-Evil-Name`. Signed is, with a
line feed after each line:

    evil-engine run 1           evil-engine remove 1
    NAME                        ID
    ID

## Later

Messages and deaths of others, and a second player, are to come in as further routes: `src/web.rs` has only what is asked
and answered, `src/pages.rs` how the pages look, `src/store.rs` what is kept.

Watching somebody play live, and playing together, are to go from player to player and not through this: it helps them to find each
other, and passes things on only where a router lets nothing through. For that iroh (QUIC between public keys, with
a relay of one's own) is to be tried first.
