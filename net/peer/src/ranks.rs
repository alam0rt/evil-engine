//! The ranked leaderboard: sends one's own runs to an evil-server, and asks it for its tables. One thing after another, in
//! lines as for the lobbies; README.md has them. Nothing of `lobby.rs` is running then, and nobody in the network is told.
//!
//! What the server answers is believed no more than what a player says: each line is taken apart before the game gets it,
//! and a run only gets into a file if `evil-run` understands all of it.
use crate::Whatever;
use crate::words::{self, MOST_TEXT};
use iroh::SecretKey;
use sha2::{Digest, Sha256};
use std::io::{BufRead, Read, Write};
use std::path::Path;
use std::time::Duration;

const MOST_ANSWER: u64 = 64 * 1024;
const MOST_ROWS: usize = 100;
const MOST_NAME: usize = 16;

pub fn run(key: &SecretKey, server: &str) -> Whatever<()> {
    let mut ranks = Ranks::new(key.clone(), server)?;
    let mut out = std::io::stdout().lock();
    writeln!(out, "ready")?;
    out.flush()?;
    for line in std::io::stdin().lock().lines() {
        for said in ranks.command(&line?) {
            writeln!(out, "{said}")?;
        }
        out.flush()?;
    }
    Ok(())
}

pub fn to_hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}
fn is_id(id: &str) -> bool {
    id.len() == 64 && id.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c))
}
/// As the server wants names: what else the game's letters have is left out.
pub fn name_for(name: &str) -> String {
    let some: String = name.chars().filter(|c| c.is_ascii_alphanumeric() || " _-.".contains(*c)).collect();
    words::clean(&some, MOST_NAME)
}

pub struct Ranks {
    web: ureq::Agent,
    server: String,
    key: SecretKey,
    name: String,
}
/// Why it did not work. How: `later` = it is worth another try; `refused` = not this one; `stop` = nor any other from this
/// player as things are, such as when somebody else has the name.
struct Not {
    how: &'static str,
    why: String,
}
fn not(why: &str) -> Not {
    Not { how: "refused", why: why.into() }
}

impl Ranks {
    pub fn new(key: SecretKey, server: &str) -> Whatever<Ranks> {
        let server = server.trim_end_matches('/');
        let plain = server.bytes().all(|c| c.is_ascii_graphic()) && server.len() < 200 && !server.contains(['@', '?', '#']);
        if !plain || !(server.starts_with("https://") || server.starts_with("http://")) {
            return Err("that is not the address of a server".into());
        }
        let web = ureq::Agent::config_builder()
            .timeout_global(Some(Duration::from_secs(20)))
            .http_status_as_error(false)
            .max_redirects(0) // what is signed goes to this server and to no other
            .user_agent("evil-net")
            .build();
        Ok(Ranks { web: web.into(), server: server.into(), key, name: String::new() })
    }

    pub fn command(&mut self, line: &str) -> Vec<String> {
        let (what, rest) = line.split_once(' ').unwrap_or((line, ""));
        match what {
            "name" => {
                self.name = name_for(rest);
                vec![]
            }
            "send" => vec![match self.send(rest) {
                Ok(true) => format!("sent {rest}"),
                Ok(false) => format!("known {rest}"),
                Err(e) => format!("{} {}", e.how, words::clean(&e.why, MOST_TEXT)),
            }],
            "board" => self.table(&format!("/v1/board/{}", rest.replace(' ', "/")), "board ", board_line),
            "ranked" => self.table(&format!("/v1/ranked/{rest}"), "ranked ", ranked_line),
            "fetch" => vec![match rest.split_once(' ').ok_or_else(|| not("fetch what?")).and_then(|(id, to)| self.fetch(id, to)) {
                Ok(()) => "fetched".into(),
                Err(e) => format!("no {}", words::clean(&e.why, MOST_TEXT)),
            }],
            _ => vec![],
        }
    }

    fn answer(&self, got: Result<ureq::http::Response<ureq::Body>, ureq::Error>, most: u64) -> Result<(u16, Vec<u8>), Not> {
        let away = |_| Not { how: "later", why: "the server does not answer".into() };
        let mut got = got.map_err(away)?;
        let mut body = Vec::new();
        got.body_mut()
            .as_reader()
            .take(most + 1)
            .read_to_end(&mut body)
            .map_err(|_| Not { how: "later", why: "the server does not answer".into() })?;
        if body.len() as u64 > most {
            return Err(not("the server says too much"));
        }
        let code = got.status().as_u16();
        if (200..300).contains(&code) {
            return Ok((code, body));
        }
        let why = words::clean(String::from_utf8_lossy(&body).lines().next().unwrap_or(""), 80);
        let why = if why.is_empty() { format!("the server says {code}") } else { why };
        let how = match code {
            401 | 403 | 409 => "stop",
            429 | 500.. => "later",
            _ => "refused",
        };
        Err(Not { how, why })
    }

    /// true = it is new there.
    fn send(&self, path: &str) -> Result<bool, Not> {
        if self.name.len() < 2 {
            return Err(Not { how: "stop", why: "a name has 2 letters at least".into() });
        }
        let mut run = Vec::new();
        let file = std::fs::File::open(path).map_err(|_| not("the run cannot be read"))?;
        file.take(evil_run::MOST_BYTES as u64 + 1).read_to_end(&mut run).map_err(|_| not("the run cannot be read"))?;
        evil_run::read(&run).map_err(|why| not(&why))?;
        let id = to_hex(&Sha256::digest(&run));
        let signature = self.key.sign(format!("evil-engine run 1\n{}\n{id}\n", self.name).as_bytes());
        let got = self
            .web
            .post(format!("{}/v1/runs", self.server))
            .header("x-evil-name", &self.name)
            .header("x-evil-key", to_hex(self.key.public().as_bytes()))
            .header("x-evil-signature", to_hex(&signature.to_bytes()))
            .send(&run[..]);
        self.answer(got, MOST_ANSWER).map(|(code, _)| code == 201)
    }

    fn table(&self, path: &str, first: &str, line: fn(&str) -> bool) -> Vec<String> {
        let ok = path.bytes().all(|c| c.is_ascii_alphanumeric() || b"/_,+-".contains(&c));
        let got = if ok { self.answer(self.web.get(format!("{}{path}", self.server)).call(), MOST_ANSWER) } else { Err(not("no such table")) };
        let rows = got.and_then(|(_, body)| {
            let text = String::from_utf8(body).map_err(|_| not("the server is not understood"))?;
            let mut lines = text.lines();
            let begins = lines.next().is_some_and(|l| l.starts_with(first));
            let rows: Vec<String> = lines.map(String::from).collect();
            if begins && rows.len() <= MOST_ROWS && rows.iter().all(|l| line(l)) { Ok(rows) } else { Err(not("the server is not understood")) }
        });
        match rows {
            Ok(rows) => std::iter::once("table".into()).chain(rows).chain(["done".into()]).collect(),
            Err(e) => vec![format!("no {}", words::clean(&e.why, MOST_TEXT))],
        }
    }

    fn fetch(&self, id: &str, to: &str) -> Result<(), Not> {
        if !is_id(id) {
            return Err(not("no such run"));
        }
        let (_, run) = self.answer(self.web.get(format!("{}/v1/runs/{id}", self.server)).call(), evil_run::MOST_BYTES as u64)?;
        if to_hex(&Sha256::digest(&run)) != id {
            return Err(not("that is another run than was asked for"));
        }
        evil_run::read(&run).map_err(|why| not(&why))?;
        let cannot = |_| not("the run cannot be kept");
        let part = format!("{to}.part");
        std::fs::write(Path::new(&part), &run).map_err(cannot)?;
        std::fs::rename(&part, to).map_err(cannot)
    }
}

fn number(word: &str, most: u64) -> Option<u64> {
    (word.bytes().all(|c| c.is_ascii_digit())).then(|| word.parse().ok())?.filter(|n| *n <= most)
}
fn name_ok(name: &str) -> bool {
    !name.is_empty() && name_for(name) == name
}
/// `run PLACE STEPS CHECKED SENT ID NAME`
fn board_line(line: &str) -> bool {
    let words: Vec<&str> = line.splitn(7, ' ').collect();
    matches!(words[..], ["run", place, steps, checked, sent, id, name] if number(place, 100).is_some() && number(steps, 1_000_000).is_some()
        && ["waiting", "true", "other"].contains(&checked) && number(sent, 1 << 40).is_some() && is_id(id) && name_ok(name))
}
/// `player PLACE POINTS STAGES NAME`
fn ranked_line(line: &str) -> bool {
    let words: Vec<&str> = line.splitn(5, ' ').collect();
    matches!(words[..], ["player", place, points, stages, name] if number(place, 100).is_some() && number(points, 1_000_000).is_some()
        && number(stages, 1000).is_some() && name_ok(name))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::BufReader;
    use std::net::TcpListener;

    type Asked = (Vec<String>, Vec<u8>); // the lines of its head, and its body
    /// A server that gives these answers, one to each call, and says what it was asked.
    fn server(answers: Vec<(u16, Vec<u8>)>) -> (Ranks, std::thread::JoinHandle<Vec<Asked>>) {
        let door = TcpListener::bind("127.0.0.1:0").unwrap();
        let at = format!("http://{}/", door.local_addr().unwrap());
        let asked = std::thread::spawn(move || {
            let mut all = Vec::new();
            for (code, body) in answers {
                let (mut to, _) = door.accept().unwrap();
                let mut from = BufReader::new(to.try_clone().unwrap());
                let mut head = Vec::new();
                loop {
                    let mut line = String::new();
                    from.read_line(&mut line).unwrap();
                    if line.trim().is_empty() {
                        break;
                    }
                    head.push(line.trim().to_string());
                }
                let length = head.iter().find_map(|l| l.to_lowercase().strip_prefix("content-length: ").and_then(|n| n.parse().ok()));
                let mut sent = vec![0; length.unwrap_or(0)];
                from.read_exact(&mut sent).unwrap();
                write!(to, "HTTP/1.1 {code} x\r\nconnection: close\r\nlocation: http://127.0.0.1:1/\r\ncontent-length: {}\r\n\r\n", body.len())
                    .unwrap();
                let _ = to.write_all(&body);
                all.push((head, sent));
            }
            all
        });
        (Ranks::new(SecretKey::from_bytes(&[7; 32]), &at).unwrap(), asked)
    }
    fn file(name: &str, text: &str) -> String {
        let path = std::env::temp_dir().join(format!("evil-net-{}-{name}", std::process::id()));
        std::fs::write(&path, text).unwrap();
        path.to_str().unwrap().into()
    }

    #[test]
    fn a_run_is_sent() {
        let text = evil_run::sample(400, "klassic");
        let answers = [(201, "kept"), (200, "there is a quicker one"), (409, "somebody else has this name\nx"), (429, "too often"), (302, "")];
        let (mut ranks, asked) = server(answers.iter().map(|(c, t)| (*c, t.as_bytes().to_vec())).collect());
        let path = file("run", &text);
        let send = format!("send {path}");
        assert_eq!(ranks.command(&send), ["stop a name has 2 letters at least"]);
        ranks.command("name ANN'S  FRIEND!");
        assert_eq!(ranks.command(&send), [format!("sent {path}")]);
        assert_eq!(ranks.command(&send), [format!("known {path}")]);
        assert_eq!(ranks.command(&send), ["stop somebody else has this name"]);
        assert_eq!(ranks.command(&send), ["later too often"]);
        assert_eq!(ranks.command(&send), ["refused the server says 302"]); // it goes nowhere else
        let asked = asked.join().unwrap();
        let (head, body) = &asked[0];
        let said = |name: &str| head.iter().find_map(|l| l.strip_prefix(&format!("{name}: "))).unwrap().to_string();
        assert_eq!(head[0], "POST /v1/runs HTTP/1.1");
        assert_eq!((body.as_slice(), said("x-evil-name")), (text.as_bytes(), "ANNS FRIEND".into()));
        let key = SecretKey::from_bytes(&[7; 32]);
        let id = to_hex(&Sha256::digest(&text));
        assert_eq!(said("x-evil-key"), to_hex(key.public().as_bytes()));
        assert_eq!(said("x-evil-signature"), to_hex(&key.sign(format!("evil-engine run 1\nANNS FRIEND\n{id}\n").as_bytes()).to_bytes()));

        assert_eq!(ranks.command(&send), ["later the server does not answer"]);
        assert_eq!(ranks.command("send /nowhere"), ["refused the run cannot be read"]);
        let bad = file("bad", "rubbish");
        assert!(ranks.command(&format!("send {bad}"))[0].starts_with("refused not a run"));
        for path in [path, bad] {
            std::fs::remove_file(path).unwrap();
        }
    }

    #[test]
    fn tables_are_looked_at() {
        let id = "a1".repeat(32);
        let good = format!("board 2\nrun 1 400 true 1700000000 {id} Joe Head\nrun 0 300 waiting 1700000001 {id} x_1\n");
        let bad =
            ["400 true", "400 maybe", "Joe Head", "Joe  Head", "board 2", "bored 2", &id, "../../etc/passwd", "run 1", "run 101", "run 0", "run -1"];
        let mut answers = vec![good.clone(), "ranked 1\nplayer 1 250 3 Ann\n".into(), "ranked 1\nplayer 1 250 Ann\n".into()];
        answers.extend(bad.chunks(2).map(|c| good.replacen(c[0], c[1], 1)));
        answers.push("x".repeat(MOST_ANSWER as usize + 1));
        let count = answers.len();
        let (mut ranks, asked) = server(answers.into_iter().map(|t| (200, t.into_bytes())).collect());
        let rows = ranks.command("board 2 1 klassic");
        assert_eq!((rows.len(), rows[0].as_str(), rows[3].as_str()), (4, "table", "done"));
        assert_eq!(ranks.command("ranked reskullpted,double-jump"), ["table", "player 1 250 3 Ann", "done"]);
        for _ in 2..count {
            let said = ranks.command("ranked klassic").pop().unwrap();
            assert!(said.starts_with("no the server"), "{said}");
        }
        assert_eq!(ranks.command("ranked ../x y"), ["no no such table"]);
        let asked = asked.join().unwrap();
        assert_eq!(asked[0].0[0], "GET /v1/board/2/1/klassic HTTP/1.1");
        assert_eq!(asked[1].0[0], "GET /v1/ranked/reskullpted,double-jump HTTP/1.1");
    }

    #[test]
    fn only_a_whole_run_gets_into_a_file() {
        let (run, other) = (evil_run::sample(400, "klassic"), evil_run::sample(300, "klassic"));
        let id = |text: &str| to_hex(&Sha256::digest(text));
        let (mut ranks, _) = server([&run, &other, "rubbish"].iter().map(|t| (200, t.as_bytes().to_vec())).collect());
        let to = file("to", "");
        assert_eq!(ranks.command(&format!("fetch {} {to}", id(&run))), ["fetched"]);
        assert_eq!(std::fs::read_to_string(&to).unwrap(), run);
        assert_eq!(ranks.command(&format!("fetch {} {to}", id(&run))), ["no that is another run than was asked for"]);
        assert!(ranks.command(&format!("fetch {} {to}", id("rubbish")))[0].starts_with("no not a run"));
        assert_eq!(ranks.command(&format!("fetch ../x {to}")), ["no no such run"]);
        assert_eq!(std::fs::read_to_string(&to).unwrap(), run);
        std::fs::remove_file(to).unwrap();
    }

    #[test]
    fn addresses() {
        let new = |at: &str| Ranks::new(SecretKey::from_bytes(&[7; 32]), at).is_ok();
        assert!(new("https://runs.example.org") && new("http://192.168.1.5:8026/"));
        for bad in ["runs.example.org", "file:///etc/passwd", "https://a b", "https://me:pw@x", ""] {
            assert!(!new(bad), "{bad}");
        }
    }
}
