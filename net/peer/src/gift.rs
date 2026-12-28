//! A map or a run that a member offers to the lobby. The others only hear what it is called; the file goes to who asks for it,
//! straight from the player who has it.
use crate::link::{Lines, write};
use crate::words::{self, MOST_TITLE};
use iroh::endpoint::SendStream;
use std::path::Path;
use std::sync::Arc;

pub const MOST_MAP: usize = 4 * 1024 * 1024;

#[derive(Clone, Copy, PartialEq)]
pub enum Kind {
    Map,
    Run,
}
impl Kind {
    pub fn read(word: &str) -> Option<Self> {
        match word {
            "map" => Some(Kind::Map),
            "run" => Some(Kind::Run),
            _ => None,
        }
    }
    fn word(self) -> &'static str {
        if self == Kind::Map { "map" } else { "run" }
    }
    fn most(self) -> usize {
        if self == Kind::Map { MOST_MAP } else { evil_run::MOST_BYTES }
    }
    /// Of a map only that it is text that begins like one: the game reads it as a file from a stranger.
    pub fn check(self, bytes: &[u8]) -> Result<(), String> {
        match self {
            Kind::Run => evil_run::read(bytes).map(|_| ()),
            Kind::Map => {
                let text = bytes.len() <= MOST_MAP && bytes.iter().all(|c| (b' '..=b'~').contains(c) || b"\r\n\t".contains(c));
                let map = bytes.split(|c| *c == b'\n').take(20).any(|l| l.starts_with(b"map format "));
                if text && map { Ok(()) } else { Err("that is not a map".into()) }
            }
        }
    }
}

/// What the others hear of it.
#[derive(Clone)]
pub struct Offer {
    pub id: u32, // another one each time, so that nobody gets another file than they chose
    pub kind: Kind,
    pub size: usize,
    pub title: String,
}
impl Offer {
    pub fn text(&self) -> String {
        format!("{} {}", self.id, self.told())
    }
    /// For the game.
    pub fn told(&self) -> String {
        format!("{} {} {}", self.kind.word(), self.size, self.title)
    }
    /// `Some(None)`: nothing any more.
    pub fn read(text: &str) -> Option<Option<Self>> {
        if text == "0" {
            return Some(None);
        }
        let [id, kind, size, title] = text.splitn(4, ' ').collect::<Vec<_>>().try_into().ok()?;
        let kind = Kind::read(kind)?;
        let size = size.parse().ok().filter(|n| (1..=kind.most()).contains(n))?;
        let id = id.parse().ok().filter(|n| *n > 0)?;
        words::is_clean(title, MOST_TITLE).then(|| Some(Offer { id, kind, size, title: title.into() }))
    }
}

/// One's own: read once, so that what is sent is what was offered.
pub struct Gift {
    pub offer: Offer,
    pub bytes: Arc<[u8]>,
}
impl Gift {
    pub fn open(id: u32, kind: Kind, title: &str, path: &str) -> Result<Self, String> {
        let long = std::fs::metadata(path).map_err(|_| "the file cannot be read")?.len();
        if long > kind.most() as u64 {
            return Err("the file is too long".into());
        }
        let bytes = std::fs::read(path).map_err(|_| "the file cannot be read")?;
        kind.check(&bytes)?;
        let title = Some(words::clean(title, MOST_TITLE)).filter(|t| !t.is_empty()).unwrap_or_else(|| "?".into());
        Ok(Gift { offer: Offer { id, kind, size: bytes.len(), title }, bytes: bytes.into() })
    }
}

pub async fn send(mut to: SendStream, bytes: Arc<[u8]>) -> Option<()> {
    write(&mut to, "have").await?;
    to.write_all(&bytes).await.ok()?;
    to.finish().ok()?;
    to.stopped().await.ok().map(|_| ())
}

/// After "fetch ID" was said. Nothing is written before all of it is there and understood.
pub async fn receive(mut lines: Lines, offer: &Offer, path: &str) -> Result<(), String> {
    match lines.next().await {
        Some(line) if line == "have" => {}
        Some(line) if line.starts_with("no ") => return Err(words::clean(&line[3..], words::MOST_TEXT)),
        _ => return Err("nobody answers there".into()),
    }
    let bytes = lines.rest(offer.size).await.ok_or("it did not come whole")?;
    offer.kind.check(&bytes)?;
    let part = format!("{path}.part");
    let cannot = |_| "it cannot be kept".to_string();
    std::fs::write(Path::new(&part), &bytes).map_err(cannot)?;
    std::fs::rename(&part, path).map_err(cannot)
}
