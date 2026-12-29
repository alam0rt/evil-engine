# Relay

Brings players in different networks together for a lobby. Anybody can run one; the game uses only the one that a player has set.
In one network, or if somebody can be reached from outside, none is needed.

It is [iroh's relay](https://docs.rs/iroh-relay) with everything already chosen:

    cargo build --release -p evil-relay         # in the folder net; Rust 1.91 or later
    sudo target/release/evil-relay relay.example.org --mail me@example.org --folder /var/lib/evil-relay

- The name has to lead to this computer. The certificate comes from Let's Encrypt by itself and is renewed; starting it accepts their terms.
- Ports: 80 and 443 (TCP), 7842 (UDP). The last one tells players their address outside, so that they can reach each other
  directly. Without it all of their lines go through the relay.
- `evil-relay.service` is a unit for systemd that leaves it nothing but its own folder and these ports. Put your name into it.

It prints its address. Players copy that and choose RELAY on the game's network page.

**To try it out**, or at a LAN party with several networks: `evil-relay --plain 0.0.0.0:3340`, and `http://ADDRESS:3340` in the game. That has no
certificate, so all lines go through it.

## What it sees

What players send each other is encrypted from one to the other: it cannot read any of it. It does see their addresses, their public keys
and who is connected with whom. It writes none of that down, only errors.

It is open to all who know its name, also to other programs that use iroh. `--most-kb` is what one player may send through it in a second (256).
When players reach each other directly, nothing goes through it.

## With the server of the ranked tables

[evil-server](../server/README.md) is another program, and neither needs the other. Both want port 443 if a server like Caddy stands
before evil-server. Then give each its own computer or address (`--ip`).
