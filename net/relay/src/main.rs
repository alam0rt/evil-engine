//! A relay for lobbies: iroh's, with everything already chosen. README.md says how to run it.
use iroh_relay::defaults::DEFAULT_RELAY_QUIC_PORT;
use iroh_relay::server::{AcmeConfig, CertConfig, ClientRateLimit, QuicConfig, RelayConfig, RelayUrls, Server, ServerConfig, TlsConfig};
use std::net::{IpAddr, Ipv6Addr, SocketAddr};
use std::num::NonZeroU32;
use std::path::PathBuf;
use std::process::ExitCode;

const HELP: &str = "evil-relay NAME --mail ADDRESS [--folder FOLDER] [--ip ADDRESS] [--most-kb N]
evil-relay --plain [ADDRESS:PORT] [--most-kb N]
  NAME       of this computer on the internet, such as relay.example.org. It gets a certificate for it
             from Let's Encrypt, whose terms you accept with this, and needs the ports 80 and 443 (TCP) and 7842 (UDP)
  --mail     where Let's Encrypt may write to; it goes to nobody else
  --folder   where the certificate is kept: evil-relay
  --ip       only at this address of the computer; if it has no IPv6: 0.0.0.0
  --plain    without a certificate, to try things out: 127.0.0.1:3340. Players behind two routers are not brought together
             directly then, all they send goes through here
  --most-kb  that one player can send in a second: 256";

type Whatever<T> = Result<T, Box<dyn std::error::Error + Send + Sync>>;

#[derive(Debug, PartialEq)]
struct Asked {
    at: At,
    most_kb: NonZeroU32,
}
#[derive(Debug, PartialEq)]
enum At {
    Name { name: String, mail: String, folder: PathBuf, ip: IpAddr },
    Plain(SocketAddr),
}

fn asked(args: impl IntoIterator<Item = String>) -> Result<Asked, String> {
    let (mut name, mut mail, mut plain) = (None, None, None);
    let (mut folder, mut ip, mut most_kb) = (PathBuf::from("evil-relay"), IpAddr::from(Ipv6Addr::UNSPECIFIED), NonZeroU32::new(256).ok_or("0")?);
    let mut args = args.into_iter().peekable();
    while let Some(word) = args.next() {
        if word == "--plain" {
            let at = args.next_if(|next| !next.starts_with('-')).unwrap_or("127.0.0.1:3340".into());
            plain = Some(at.parse().map_err(|_| format!("--plain: {at} is not like 127.0.0.1:3340"))?);
        } else if let Some(option) = word.strip_prefix("--") {
            let what = args.next().ok_or_else(|| if option == "help" { HELP.into() } else { format!("{word} what?") })?;
            match option {
                "mail" => mail = Some(what),
                "folder" => folder = what.into(),
                "ip" => ip = what.parse().map_err(|_| format!("--ip: {what} is no address"))?,
                "most-kb" => {
                    most_kb = what.parse().ok().filter(|kb: &NonZeroU32| kb.get() < 1 << 20).ok_or("--most-kb: not a number from 1 to 1048575")?
                }
                _ => return Err(HELP.into()),
            }
        } else if name.replace(word).is_some() {
            return Err(HELP.into());
        }
    }
    let at = match (name, plain) {
        (None, Some(at)) => At::Plain(at),
        (Some(name), None) => {
            let ok = |part: &str| !part.is_empty() && part.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-');
            if !name.contains('.') || !name.split('.').all(ok) || name.parse::<IpAddr>().is_ok() {
                return Err(format!("{name} is not a name like relay.example.org"));
            }
            let mail = mail.filter(|m| m.contains('@')).ok_or("--mail ADDRESS is needed for the certificate")?;
            At::Name { name, mail, folder, ip }
        }
        _ => return Err(HELP.into()),
    };
    Ok(Asked { at, most_kb })
}

fn config(asked: Asked) -> Whatever<ServerConfig> {
    let mut all = ServerConfig::default();
    let mut limit = ClientRateLimit::new(asked.most_kb.saturating_mul(NonZeroU32::new(1024).ok_or("0")?));
    limit.max_burst_bytes = Some(limit.bytes_per_second.saturating_mul(NonZeroU32::new(4).ok_or("0")?));
    let mut relay = match asked.at {
        At::Plain(at) => RelayConfig::new(at),
        At::Name { name, mail, folder, ip } => {
            std::fs::create_dir_all(&folder).map_err(|e| format!("{}: {e}", folder.display()))?;
            let acme = AcmeConfig::letsencrypt(true).domains(vec![name.clone()]).contact(vec![format!("mailto:{mail}")]).cache_path(folder);
            let tls = rustls::ServerConfig::builder_with_provider(iroh_relay::tls::default_provider()).with_safe_default_protocol_versions()?;
            let cert = CertConfig::LetsEncrypt { acme_config: acme, server_config_builder: tls.with_no_client_auth() };
            let mut relay = RelayConfig::new((ip, 80));
            relay.tls = Some(TlsConfig::new((ip, 443), cert));
            relay.relay_urls = Some(RelayUrls::new([format!("https://{name}/").parse()?])?);
            // By this players learn their address outside, without which they cannot reach each other directly.
            all.quic = Some(QuicConfig::new((ip, DEFAULT_RELAY_QUIC_PORT)));
            relay
        }
    };
    relay.limits.client_rx = Some(limit);
    all.relay = Some(relay);
    Ok(all)
}

async fn run(asked: Asked) -> Whatever<()> {
    let name = if let At::Name { name, .. } = &asked.at { Some(name.clone()) } else { None };
    let mut server = Server::spawn(config(asked)?).await?;
    let url = name.map_or_else(|| format!("http://{}", server.http_addr().map(|a| a.to_string()).unwrap_or_default()), |n| format!("https://{n}"));
    println!("{url}\nPlayers copy that address and choose RELAY on the game's network page.");
    let mut end = tokio::signal::unix::signal(tokio::signal::unix::SignalKind::terminate())?;
    tokio::select! {
        ended = server.join() => Ok(ended??),
        _ = tokio::signal::ctrl_c() => Ok(server.shutdown().await?),
        _ = end.recv() => Ok(server.shutdown().await?),
    }
}

#[tokio::main]
async fn main() -> ExitCode {
    let asked = match asked(std::env::args().skip(1)) {
        Ok(asked) => asked,
        Err(why) => {
            eprintln!("{why}");
            return ExitCode::FAILURE;
        }
    };
    // Only what goes wrong; who is here is not written down.
    tracing_subscriber::fmt().with_max_level(tracing_subscriber::filter::LevelFilter::ERROR).with_ansi(false).with_writer(std::io::stderr).init();
    match run(asked).await {
        Ok(()) => ExitCode::SUCCESS,
        Err(why) => {
            eprintln!("{why}");
            ExitCode::FAILURE
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use iroh::{Endpoint, EndpointAddr, RelayMode, RelayUrl, endpoint::presets};
    use std::time::Duration;

    fn said(line: &str) -> Result<Asked, String> {
        asked(line.split_whitespace().map(String::from))
    }

    #[test]
    fn arguments() {
        assert_eq!(said("--plain").map(|a| a.at), Ok(At::Plain(([127, 0, 0, 1], 3340).into())));
        assert_eq!(said("--plain 0.0.0.0:99 --most-kb 5").map(|a| a.most_kb.get()), Ok(5));
        let Ok(Asked { at: At::Name { name, ip, .. }, .. }) = said("relay.example.org --mail me@example.org --ip 0.0.0.0") else { panic!() };
        assert_eq!((name.as_str(), ip.is_unspecified(), ip.is_ipv4()), ("relay.example.org", true, true));
        for bad in [
            "",
            "relay.example.org",
            "relay.example.org --mail me",
            "localhost --mail a@b",
            "10.0.0.1 --mail a@b",
            "a..b --mail a@b",
            "a.b/c --mail a@b",
            "a.b c.d --mail a@b",
            "a.b --plain",
            "--plain here",
            "--plain --most-kb 0",
            "--plain --most-kb 9999999",
            "--mail",
            "--what 1",
            "--help",
        ] {
            assert!(said(bad).is_err(), "{bad}");
        }
    }

    #[tokio::test]
    async fn starts() -> Whatever<()> {
        let server = Server::spawn(config(said("--plain 127.0.0.1:0")?)?).await?;
        assert_ne!(server.http_addr().map_or(0, |a| a.port()), 0);
        Ok(server.shutdown().await?)
    }

    /// Two players who know nothing of each other but the relay.
    #[tokio::test]
    async fn passes_on() -> Whatever<()> {
        let server = Server::spawn(config(said("--plain 127.0.0.1:0")?)?).await?;
        let url: RelayUrl = format!("http://{}", server.http_addr().ok_or("no address")?).parse()?;
        let player = async || {
            let player = Endpoint::builder(presets::Minimal).alpns(vec![b"test".to_vec()]).relay_mode(RelayMode::custom([url.clone()]));
            player.bind().await
        };
        let (one, two) = (player().await?, player().await?);
        let answers = async {
            two.online().await;
            let line = two.accept().await.ok_or("closed")?.await?;
            let (mut send, mut get) = line.accept_bi().await?;
            send.write_all(&get.read_to_end(99).await?).await?;
            send.finish()?;
            line.closed().await;
            Whatever::Ok(())
        };
        let asks = async {
            two.online().await;
            let line = one.connect(EndpointAddr::new(two.id()).with_relay_url(url.clone()), b"test").await?;
            let (mut send, mut get) = line.open_bi().await?;
            send.write_all(b"hello").await?;
            send.finish()?;
            let back = get.read_to_end(99).await?;
            line.close(0u32.into(), b"");
            Whatever::Ok(back)
        };
        let (answers, asks) = tokio::time::timeout(Duration::from_secs(20), async { tokio::join!(answers, asks) }).await?;
        answers?;
        assert_eq!(asks?, b"hello");
        assert!(server.metrics().server.send_packets_recv.get() > 0, "it went another way");
        Ok(())
    }
}
