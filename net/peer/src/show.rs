//! The stage that is played here, as it goes to those who watch: the lines of a replay, from its start on. Everybody
//! reads them at their own speed, and the player's game never waits.
use evil_run::Reader;
use std::sync::{Arc, Mutex};
use tokio::sync::watch;

const MOST_LINES: usize = 400_000;

/// Is this line one that is known while the stage is still played, and as the game writes it?
pub fn takes(reader: &mut Reader, line: &str) -> bool {
    let what = line.split(' ').next().unwrap_or("");
    let first = ["made", "stage", "kind", "seed", "player", "buttons"].contains(&what);
    if !(first || ["view", "set", "k", "s"].contains(&what)) {
        return false;
    }
    // The game starts at the first buttons, with all that is needed for it.
    let begun = reader.steps() > 0;
    reader.line(line).is_some() && !(first && begun) && (reader.steps() == 0 || reader.can_begin())
}

#[derive(Default)]
struct Stage {
    number: u64,
    lines: Vec<Arc<str>>,
    over: bool,
}
#[derive(Default)]
struct Kept {
    stage: Mutex<Stage>,
}
pub struct Show {
    kept: Arc<Kept>,
    news: watch::Sender<()>,
    reader: Option<Reader>,
}
impl Show {
    pub fn new() -> Self {
        Show { kept: Arc::default(), news: watch::Sender::new(()), reader: None }
    }
    pub fn begin(&mut self) {
        let mut stage = self.kept.stage.lock().unwrap();
        *stage = Stage { number: stage.number + 1, ..Stage::default() };
        self.reader = Some(Reader::default());
        drop(stage);
        self.news.send_replace(());
    }
    /// The stage was left; what was played of it can be seen to the end.
    pub fn end(&mut self) {
        self.kept.stage.lock().unwrap().over = true;
        self.reader = None;
        self.news.send_replace(());
    }
    /// false = our own game wrote something that the others would refuse.
    pub fn line(&mut self, line: &str) -> bool {
        let Some(reader) = &mut self.reader else { return true };
        let mut stage = self.kept.stage.lock().unwrap();
        if stage.lines.len() >= MOST_LINES || !takes(reader, line) {
            stage.over = true;
            self.reader = None;
            drop(stage);
            self.news.send_replace(());
            return false;
        }
        stage.lines.push(line.into());
        drop(stage);
        self.news.send_replace(());
        true
    }
    pub fn seat(&self) -> Seat {
        Seat { kept: self.kept.clone(), news: self.news.subscribe(), number: 0, at: 0, over: true }
    }
}

/// One who watches.
pub struct Seat {
    kept: Arc<Kept>,
    news: watch::Receiver<()>,
    number: u64,
    at: usize,
    over: bool,
}
impl Seat {
    /// The next lines, as many as there are: "begin", a run's, "end". None = the player has left.
    pub async fn next(&mut self) -> Option<Vec<Arc<str>>> {
        loop {
            self.news.borrow_and_update();
            let lines = self.there();
            if !lines.is_empty() {
                return Some(lines);
            }
            self.news.changed().await.ok()?;
        }
    }
    fn there(&mut self) -> Vec<Arc<str>> {
        let stage = self.kept.stage.lock().unwrap();
        let mut out = Vec::new();
        if stage.number != self.number {
            if !self.over {
                out.push("end".into());
            }
            (self.number, self.at, self.over) = (stage.number, 0, false);
            out.push("begin".into());
        }
        let to = stage.lines.len().min(self.at + 1000);
        out.extend_from_slice(&stage.lines[self.at..to]);
        self.at = to;
        if stage.over && !self.over && to == stage.lines.len() {
            self.over = true;
            out.push("end".into());
        }
        out
    }
}
