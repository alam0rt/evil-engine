//! Lobbies, chat and watching each other play, for Evil Engine. The game starts this program and talks with it in lines
//! of text over its input and output; README.md has them. It is a program of its own so that nothing that comes from
//! the network is in the same memory as the game.
mod gift;
mod link;
mod lobby;
mod ranks;
mod show;
#[cfg(test)]
mod tests;
mod words;

use iroh::endpoint::{QuicTransportConfig, presets};
use iroh::{Endpoint, RelayMode, RelayUrl, SecretKey};
use iroh_mdns_address_lookup::MdnsAddressLookup;
use std::io::{BufRead, Write};
use std::path::Path;
use std::process::ExitCode;
use std::time::Duration;
use tokio::sync::mpsc;

const HELP: &str = "evil-net --key FILE [--relay ADDRESS] [--no-lan]
evil-net --key FILE --ranks SERVER
  --key      who you are, for the others; made if it is not there
  --relay    of an iroh-relay, for players in other networks: https://relay.example.org
  --no-lan   lobbies in this network are not looked for, and nothing is said in it
  --ranks    no lobbies at all: only sends runs to an evil-server, and asks it for the tables";

type Whatever<T> = Result<T, Box<dyn std::error::Error + Send + Sync>>;

fn main() -> ExitCode {
    let (mut key, mut relay, mut ranks, mut lan) = (None, None, None, true);
    let mut args = std::env::args().skip(1);
    while let Some(arg) = args.next() {
        match arg.as_str() {
            "--key" => key = args.next(),
            "--relay" => relay = args.next(),
            "--ranks" => ranks = args.next(),
            "--no-lan" => lan = false,
            _ => key = None,
        }
    }
    let Some(key) = key else {
        eprintln!("{HELP}");
        return ExitCode::FAILURE;
    };
    let done = match ranks {
        Some(server) => read_key(Path::new(&key)).and_then(|key| ranks::run(&key, &server)),
        None => start(Path::new(&key), relay, lan),
    };
    match done {
        Ok(()) => ExitCode::SUCCESS,
        Err(why) => {
            println!("no {}", words::clean(&why.to_string(), words::MOST_TEXT));
            ExitCode::FAILURE
        }
    }
}

fn read_key(path: &Path) -> Whatever<SecretKey> {
    use std::os::unix::fs::OpenOptionsExt;
    match std::fs::read(path) {
        Ok(bytes) => {
            let bytes: [u8; 32] = bytes.try_into().map_err(|_| format!("{} is not a key", path.display()))?;
            Ok(SecretKey::from_bytes(&bytes))
        }
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => {
            let key = SecretKey::generate();
            let mut file = std::fs::OpenOptions::new().write(true).create_new(true).mode(0o600).open(path)?;
            file.write_all(&key.to_bytes())?;
            Ok(key)
        }
        Err(e) => Err(e.into()),
    }
}

/// `lan` = false in tests, which are not to call into somebody's network.
async fn bind(key: SecretKey, relay: Option<RelayUrl>, lan: bool) -> Whatever<(Endpoint, Option<MdnsAddressLookup>)> {
    // A player whose computer has gone is out of the lobby after this time.
    let quiet = QuicTransportConfig::builder()
        .max_idle_timeout(Some(Duration::from_secs(15).try_into()?))
        .keep_alive_interval(Duration::from_secs(4))
        .max_concurrent_bidi_streams(1u32.into())
        .max_concurrent_uni_streams(0u32.into())
        .build();
    let relay = relay.map_or(RelayMode::Disabled, |r| RelayMode::custom([r]));
    let net = Endpoint::builder(presets::Minimal)
        .secret_key(key)
        .alpns(vec![lobby::ALPN.to_vec()])
        .relay_mode(relay)
        .transport_config(quiet)
        .bind()
        .await?;
    if !lan {
        return Ok((net, None));
    }
    let lan = MdnsAddressLookup::builder().service_name("evil-engine").discovery_cadence(Duration::from_secs(3)).build(net.id())?;
    net.address_lookup()?.add(lan.clone());
    Ok((net, Some(lan)))
}

fn start(key: &Path, relay: Option<String>, lan: bool) -> Whatever<()> {
    let key = read_key(key)?;
    let relay = relay.map(|r| r.parse()).transpose().map_err(|_| "that is not the address of a relay")?;
    let (command, commands) = mpsc::channel(256);
    let (out, mut said) = mpsc::channel::<String>(1024);
    // Threads of their own for the game's pipes: these wait, and nothing else does.
    std::thread::spawn(move || {
        for line in std::io::stdin().lock().lines() {
            let Ok(line) = line else { break };
            if command.blocking_send(line).is_err() {
                break;
            }
        }
    });
    let writer = std::thread::spawn(move || {
        let mut to = std::io::stdout().lock();
        while let Some(line) = said.blocking_recv() {
            if writeln!(to, "{line}").and_then(|()| to.flush()).is_err() {
                std::process::exit(0); // the game is gone
            }
        }
    });
    let threads = tokio::runtime::Builder::new_multi_thread().worker_threads(2).enable_all().build()?;
    threads.block_on(async {
        let online = relay.is_some();
        let (net, lan) = bind(key, relay, lan).await?;
        lobby::run(net, lan, online, commands, out).await;
        Whatever::Ok(())
    })?;
    threads.shutdown_timeout(Duration::from_secs(1));
    let _ = writer.join();
    Ok(())
}
