use crate::{bind, lobby, words};
use iroh::SecretKey;
use std::time::Duration;
use tokio::sync::mpsc;
use tokio::time::timeout;

struct Player {
    to: mpsc::Sender<String>,
    from: mpsc::Receiver<String>,
}
impl Player {
    async fn new(name: &str) -> Self {
        let (net, lan) = bind(SecretKey::generate(), None, false).await.unwrap();
        let (to, commands) = mpsc::channel(256);
        let (out, from) = mpsc::channel(100_000);
        tokio::spawn(lobby::run(net, lan, false, commands, out));
        let mut player = Player { to, from };
        player.hears("ready ").await;
        player.does("version abc-1").await;
        player.does(&format!("name {name}")).await;
        player
    }
    async fn does(&self, line: &str) {
        self.to.send(line.into()).await.unwrap();
    }
    /// The first line that begins so; those before it are passed over.
    async fn hears(&mut self, start: &str) -> String {
        let mut before = Vec::new();
        let found = timeout(Duration::from_secs(10), async {
            loop {
                let line = self.from.recv().await.expect("the player is gone");
                if line.starts_with(start) {
                    return line;
                }
                before.push(line);
            }
        });
        found.await.unwrap_or_else(|_| panic!("never heard {start:?}, only {before:?}"))
    }
    async fn hosts(&mut self) -> String {
        self.does("host The  Pit").await;
        self.hears("lobby 0 The Pit").await;
        self.hears("invite ").await["invite ".len()..].to_string()
    }
}

fn first_lines() -> Vec<String> {
    let text = evil_run::sample(50, "klassic");
    let live = |l: &&str| !["skullmonkeys", "rules", "steps", "k", "s", "p", "g"].contains(&l.split(' ').next().unwrap());
    text.lines().filter(live).map(|l| format!("run {l}")).collect()
}

#[tokio::test(flavor = "multi_thread")]
async fn a_lobby() {
    let (mut a, mut b, mut c) = (Player::new("Ann").await, Player::new("Bob  the 2nd\u{7}").await, Player::new("Cy").await);
    let invite = a.hosts().await;
    b.does(&format!("join {invite}")).await;
    b.hears("lobby 1 The Pit").await;
    b.hears("member 0 0 0 0 abc-1 Ann").await;
    a.hears("member 1 0 0 0 abc-1 Bob the 2nd").await;
    c.does(&format!("join {invite}")).await;
    c.hears("member 1 0 0 0 abc-1 Bob the 2nd").await;
    b.hears("member 2 0 0 0 abc-1 Cy").await;

    b.does("say  hello   there").await;
    for p in [&mut a, &mut b, &mut c] {
        p.hears("chat 1 hello there").await;
    }
    a.does("say hi").await;
    c.hears("chat 0 hi").await;

    b.does("name Bobby").await;
    c.hears("member 1 0 0 0 abc-1 Bobby").await;
    b.does("leave").await;
    b.hears("alone").await;
    c.hears("left 1").await;
    a.hears("left 1").await;
    drop(a.to); // the host's game is closed
    c.hears("alone").await;
}

#[tokio::test(flavor = "multi_thread")]
async fn watching() {
    let (mut a, mut b) = (Player::new("Ann").await, Player::new("Bob").await);
    let invite = a.hosts().await;
    b.does(&format!("join {invite}")).await;
    b.hears("member 1").await;
    b.does("watch 0").await;
    b.hears("no they do not want to be watched").await;
    // The stage is played already when somebody comes.
    a.does("begin").await;
    for line in first_lines() {
        a.does(&line).await;
    }
    a.does("run k 50 2000 0").await;
    a.does("run s da1e2790 aa51171d 41061027").await;
    a.does("allow 1").await;
    b.hears("member 0 1 2 1 abc-1 Ann").await;
    b.does("watch 0").await;
    b.hears("begin").await;
    a.hears("watched 1").await;
    for line in first_lines() {
        assert_eq!(b.hears("run ").await, line);
    }
    b.hears("run k 50 2000 0").await;
    b.hears("run s da1e2790").await;
    a.does("run k 7 40 40").await;
    b.hears("run k 7 40 40").await;
    // The next stage, and then no more.
    a.does("begin").await;
    b.hears("end").await;
    b.hears("begin").await;
    a.does("allow 0").await;
    b.hears("unwatched").await;
    a.hears("watched 0").await;
    a.does("allow 1").await;
    b.hears("member 0 1").await;
    b.does("watch 0").await;
    a.hears("watched 1").await;
    b.does("unwatch").await;
    a.hears("watched 0").await;
    b.does("watch 1").await;
    b.hears("no there is nobody").await;
}

#[tokio::test(flavor = "multi_thread")]
async fn sharing() {
    let folder = std::env::temp_dir().join(format!("evil-net-test-{}", std::process::id()));
    std::fs::create_dir_all(&folder).unwrap();
    let file = |name: &str| folder.join(name).to_str().unwrap().to_string();
    let map = format!("stage MAPS 1\nmap format 1\n{}", "kinds 1 2 : 65\n".repeat(20_000));
    let run = evil_run::sample(50, "klassic");
    std::fs::write(file("a map.smm"), &map).unwrap();
    std::fs::write(file("run"), &run).unwrap();
    std::fs::write(file("secret"), "root:x:0:0\n").unwrap();
    let (mut a, mut b, mut c) = (Player::new("Ann").await, Player::new("Bob").await, Player::new("Cy").await);
    a.does(&format!("offer map {}\tPit", file("a map.smm"))).await;
    a.hears("no you are in no lobby").await;
    let invite = a.hosts().await;
    b.does(&format!("join {invite}")).await;
    b.hears("member 1").await;
    a.does(&format!("offer map {}\tDeep  Pit", file("a map.smm"))).await;
    a.hears(&format!("offer 0 map {} Deep Pit", map.len())).await;
    b.hears(&format!("offer 0 map {} Deep Pit", map.len())).await;
    b.does(&format!("offer run {}\tMine", file("run"))).await;
    b.hears(&format!("offer 1 run {} Mine", run.len())).await;
    // One who comes later hears of both, and gets a guest's too.
    c.does(&format!("join {invite}")).await;
    c.hears("offer 0 map").await;
    c.hears("offer 1 run").await;
    c.does(&format!("fetch 0 {}", file("got map"))).await;
    c.hears("fetched").await;
    assert_eq!(std::fs::read_to_string(file("got map")).unwrap(), map);
    c.does(&format!("fetch 1 {}", file("got run"))).await;
    c.hears("fetched").await;
    assert_eq!(std::fs::read_to_string(file("got run")).unwrap(), run);
    c.does(&format!("fetch 2 {}", file("none"))).await;
    c.hears("no it is not offered any more").await;
    // Only maps and runs, never another file.
    a.does(&format!("offer map {}\tX", file("secret"))).await;
    a.hears("no that is not a map").await;
    b.hears("offer 0 -").await;
    b.does(&format!("fetch 0 {}", file("none"))).await;
    b.hears("no it is not offered any more").await;
    a.does(&format!("offer map {}\tX", file("a map.smm"))).await;
    b.hears("offer 0 map").await;
    // Nobody from outside of the lobby.
    let stranger = bind(SecretKey::generate(), None, false).await.unwrap().0;
    let at = invite.parse::<iroh_tickets::endpoint::EndpointTicket>().unwrap().endpoint_addr().clone();
    let link = stranger.connect(at, lobby::ALPN).await.unwrap();
    let (mut to, mut from) = link.open_bi().await.unwrap();
    to.write_all(b"fetch 3\nfetch 2\n").await.unwrap();
    let answer = timeout(Duration::from_secs(10), from.read_to_end(10_000_000)).await.expect("no answer").unwrap_or_default();
    assert_eq!(String::from_utf8(answer).unwrap(), "no it is not offered any more\n");
    assert!(!folder.join("none").exists() && !folder.join("none.part").exists());
    // Nothing goes along into the next lobby.
    b.does("leave").await;
    a.hears("left 1").await;
    b.does(&format!("join {invite}")).await;
    b.hears("offer 0 map").await;
    a.does("say end").await;
    c.hears("chat 0 end").await;
    std::fs::remove_dir_all(&folder).unwrap();
}

#[tokio::test(flavor = "multi_thread")]
async fn muting() {
    let (mut a, mut b, mut c) = (Player::new("Ann").await, Player::new("Bob").await, Player::new("Cy").await);
    let invite = a.hosts().await;
    b.does(&format!("join {invite}")).await;
    b.hears("member 1").await;
    c.does(&format!("join {invite}")).await;
    c.hears("member 2").await;
    // A guest mutes a guest: only for themselves. Then the host does.
    c.does("mute 1 1").await;
    c.hears("muted 1 1").await;
    b.does("say one").await;
    assert_eq!(a.hears("chat").await, "chat 1 one");
    a.does("say two").await;
    assert_eq!(c.hears("chat").await, "chat 0 two");
    c.does("mute 1 0").await;
    c.hears("muted 1 0").await;
    a.hears("chat 0 two").await;
    a.does("mute 1 1").await;
    a.hears("muted 1 1").await;
    // Another name and another number do not help.
    b.does("leave").await;
    a.hears("left 1").await;
    b.does("name Bert").await;
    b.does(&format!("join {invite}")).await;
    a.hears("muted 3 1").await;
    b.hears("member 3").await;
    b.does("say three").await;
    c.hears("chat 3 three").await;
    c.does("say four").await;
    assert_eq!(a.hears("chat").await, "chat 2 four");
    // Nobody can mute themselves, or who is not there.
    a.does("mute 0 1").await;
    a.does("mute 9 1").await;
    a.does("say five").await;
    a.hears("chat 0 five").await;
}

#[test]
fn offers() {
    use crate::gift::Offer;
    for good in ["1 map 100 Pit", "7 run 5 A long title"] {
        assert_eq!(Offer::read(good).unwrap().unwrap().text(), good);
    }
    assert!(Offer::read("0").unwrap().is_none());
    for bad in [
        "",
        "1",
        "0 map 100 Pit",
        "1 map 0 Pit",
        "1 map 99999999 Pit",
        "1 run 1048577 Pit",
        "1 exe 5 Pit",
        "1 map 5 ",
        "1 map 5  Pit",
        "-1 map 5 Pit",
    ] {
        assert!(Offer::read(bad).is_none(), "{bad:?}");
    }
}

#[tokio::test(flavor = "multi_thread")]
async fn strangers() {
    let (mut a, mut b) = (Player::new("Ann").await, Player::new("Bob").await);
    let invite = a.hosts().await;
    a.does("allow 1").await;
    let stranger = bind(SecretKey::generate(), None, false).await.unwrap().0;
    let at = invite.parse::<iroh_tickets::endpoint::EndpointTicket>().unwrap().endpoint_addr().clone();
    let ask = async |line: String| {
        let link = stranger.connect(at.clone(), lobby::ALPN).await.unwrap();
        let (mut to, mut from) = link.open_bi().await.unwrap();
        to.write_all(line.as_bytes()).await.unwrap();
        let answer = timeout(Duration::from_secs(10), from.read_to_end(1000)).await.expect("no answer, and no end");
        String::from_utf8(answer.unwrap_or_default()).unwrap()
    };
    assert_eq!(ask("watch\n".into()).await, "no you are not in their lobby\n");
    // Somebody else's address: the host's own.
    assert_eq!(ask(format!("hello 0 0 0 v {invite} Ann\n")).await, "no they have another version\n");
    assert_eq!(ask("nonsense\n".into()).await, "no they have another version\n");
    assert_eq!(ask("x".repeat(100_000)).await, "");
    assert_eq!(ask("hello \u{1b}[2J\n".into()).await, "");
    // And the lobby is as it was.
    b.does(&format!("join {invite}")).await;
    b.hears("member 1").await;
    for n in 0..30 {
        b.does(&format!("say {n}")).await;
    }
    b.hears("no you say too much").await;
    b.hears("alone").await;
    a.hears("left 1").await;
    b.does("join rubbish").await;
    b.hears("no that is not an invitation").await;
}

#[test]
fn letters() {
    assert_eq!(words::clean("  a\t\u{202e}b \n c  ", 4), "a b");
    assert!(words::is_clean("a b", 3));
    for bad in ["", " a", "a  b", "a b ", "a\nb", "abcd"] {
        assert!(!words::is_clean(bad, 3), "{bad:?}");
    }
    assert_eq!(words::place("2", "1"), Some((2, 1)));
    assert_eq!(words::place("0", "0"), Some((0, 0)));
    assert_eq!(words::place("29", "1"), None);
}

/// Damaged lines from the player who is watched: whatever gets past is a run's line, and in its place.
#[test]
fn damaged_runs() {
    let mut luck = 1u32;
    let mut next = |most: usize| {
        luck = luck.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
        (luck >> 8) as usize % most
    };
    let good: Vec<String> = first_lines().iter().map(|l| l["run ".len()..].to_string()).collect();
    let (mut whole, mut refused) = (0, 0);
    for _ in 0..20_000 {
        let mut lines = good.clone();
        lines.extend(["k 50 2000 0".into(), "s da1e2790 aa51171d 41061027".into(), "set 50 wide 0".into(), "k 3 0 0".into()]);
        match next(4) {
            0 => drop(lines.remove(next(good.len()))),
            1 => lines.swap(next(good.len()), good.len()),
            2 => {
                let line = next(lines.len());
                let at = next(lines[line].len());
                lines[line].replace_range(at..=at, ["%", " ", "-", "9", "f"][next(5)]);
            }
            _ => {}
        }
        let mut reader = evil_run::Reader::default();
        if lines.iter().all(|l| crate::show::takes(&mut reader, l)) {
            assert!(reader.can_begin() && reader.steps() > 0 && reader.place().is_some());
            whole += 1;
        } else {
            refused += 1;
        }
    }
    assert!(whole > 5000 && refused > 5000, "{whole} {refused}");
    let mut reader = evil_run::Reader::default();
    assert!(!crate::show::takes(&mut reader, "k 1 0 0"), "buttons before the start");
    let mut reader = evil_run::Reader::default();
    for line in &good {
        assert!(crate::show::takes(&mut reader, line), "{line}");
    }
    for bad in ["steps 5", "rules klassic", "g 1 1 1", "p 1 1 1 1", "", "begin"] {
        assert!(!crate::show::takes(&mut reader, bad), "{bad}");
    }
}
