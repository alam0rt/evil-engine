//! What a run says about itself. The game reads the same lines (`mods/replays/pc/replays_pc.c`), and trusts them
//! more than one should trust a stranger: only what is wholly right gets past here.

pub const MOST_BYTES: usize = 1024 * 1024;
const MOST_LINE: usize = 4000; // the game's buffer has 8192
const MOST_STEPS: u32 = 1_000_000; // more than four hours
const CHECK: u32 = 50; // REPLAY_CHECK

#[derive(Debug, PartialEq)]
pub struct Run {
    pub level: u8,
    pub stage: u8,
    pub rules: String,
    pub steps: u32,
    pub made: String,
}

/// The rules are a part of a file's name in the game.
pub fn rules_ok(rules: &str) -> bool {
    (1..=95).contains(&rules.len())
        && rules.bytes().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || b"_,+-".contains(&c))
        && rules.as_bytes()[0].is_ascii_lowercase()
        && !["test", "crash", "mixed"].contains(&rules) // which the game does not judge
}
/// `level`, `stage`: of the levels on the disc. A map of one's own is another thing for everybody.
pub fn place_ok(level: u8, stage: u8) -> bool {
    (1..=25).contains(&level) && (1..=20).contains(&stage)
}

fn digits(word: &str) -> Option<&str> {
    (!word.is_empty() && word.bytes().all(|c| c.is_ascii_hexdigit())).then_some(word)
}
fn hex(word: &str) -> Option<u32> {
    u32::from_str_radix(digits(word)?, 16).ok()
}
fn count(word: &str) -> Option<u32> {
    word.bytes().all(|c| c.is_ascii_digit()).then(|| word.parse().ok())?
}
fn within(word: &str, low: i32, high: i32) -> Option<i32> {
    let number: i32 = word.parse().ok()?;
    (low..=high).contains(&number).then_some(number)
}
fn once<T>(to: &mut Option<T>, value: T) -> Option<()> {
    to.is_none().then(|| *to = Some(value))
}

pub fn read(bytes: &[u8]) -> Result<Run, String> {
    if bytes.len() > MOST_BYTES {
        return Err("too large".into());
    }
    if !bytes.iter().all(|c| *c == b'\n' || (b' '..=b'~').contains(c)) {
        return Err("not a run: it is not plain text".into());
    }
    let text = std::str::from_utf8(bytes).map_err(|_| "not a run: it is not plain text")?;
    let mut lines = text.lines();
    if lines.next() != Some("skullmonkeys replay 1") {
        return Err("not a run, or of another version".into());
    }
    let mut all = Reader::default();
    for (number, line) in lines.enumerate() {
        if all.line(line).is_none() {
            return Err(format!("line {} is not understood", number + 2));
        }
    }
    all.whole().ok_or_else(|| "something is missing, or does not go together".into())
}

/// Takes the lines in as they come: of a file, or of a run that is still being played.
#[derive(Default)]
pub struct Reader {
    made: Option<String>,
    place: Option<(u8, u8)>,
    kind: Option<i32>,
    rules: Option<String>,
    steps: Option<u32>,
    seed: Option<u32>,
    player: Option<()>,
    buttons: Option<()>,
    views: u32,
    sets: u32,
    keys: u32,
    sums: u32,
    looks: u32,
}

impl Reader {
    /// None = it is not as the game writes it. Nothing of that run is to be believed then.
    pub fn line(&mut self, line: &str) -> Option<()> {
        if line.len() > MOST_LINE || !line.bytes().all(|c| (b' '..=b'~').contains(&c)) {
            return None;
        }
        let (what, rest) = line.split_once(' ')?;
        if what == "set" {
            // Names and numbers in turn; the game takes those that it knows.
            let (at, settings) = rest.split_once(' ')?;
            self.changes_at(at)?;
            self.sets += 1;
            let ok = |c: u8| c.is_ascii_alphanumeric() || b"_- .".contains(&c);
            return settings.bytes().all(ok).then_some(());
        }
        let words: Vec<&str> = rest.split(' ').collect();
        match (what, words.as_slice()) {
            ("k", [steps, held, pressed]) => {
                let n = count(steps).filter(|n| (1..=MOST_STEPS).contains(n))?;
                (hex(held)? <= 0xffff && hex(pressed)? <= 0xffff).then_some(())?;
                self.keys = self.keys.checked_add(n).filter(|n| *n <= MOST_STEPS)?;
            }
            ("s", [who, things, luck]) => {
                for sum in [who, things, luck] {
                    (hex(sum).is_some() && sum.len() == 8).then_some(())?;
                }
                self.sums += 1;
            }
            ("g", [steps, x, y]) => {
                let n = count(steps).filter(|n| (1..=MOST_STEPS).contains(n))?;
                self.looks = self.looks.checked_add(n).filter(|n| *n <= MOST_STEPS)?;
                within(x, -65535, 65535)?;
                within(y, -65535, 65535)?;
            }
            ("p", [sprite, frame, flip, scale]) => {
                hex(sprite)?;
                within(frame, 0, 4095)?;
                within(flip, 0, 3)?;
                hex(scale).filter(|n| *n <= 0x100000)?;
            }
            ("made", [version]) => {
                let ok = |c: u8| c.is_ascii_alphanumeric() || b"._-".contains(&c);
                (version.len() <= 60 && version.bytes().all(ok)).then_some(())?;
                once(&mut self.made, version.to_string())?;
            }
            ("stage", [level, stage]) => {
                let place = (level.parse().ok()?, stage.parse().ok()?);
                place_ok(place.0, place.1).then_some(())?;
                once(&mut self.place, place)?;
            }
            ("kind", [kind]) => once(&mut self.kind, within(kind, 0, 3)?)?,
            ("rules", [rules]) => {
                rules_ok(rules).then_some(())?;
                once(&mut self.rules, rules.to_string())?;
            }
            ("steps", [steps]) => once(&mut self.steps, count(steps).filter(|n| (1..=MOST_STEPS).contains(n))?)?,
            ("seed", [seed]) => once(&mut self.seed, hex(seed)?)?,
            ("player", [bytes]) => {
                (bytes.len() == 128 && digits(bytes).is_some()).then_some(())?;
                once(&mut self.player, ())?;
            }
            ("buttons", three @ [_, _, _]) => {
                three.iter().all(|b| hex(b).is_some_and(|b| b <= 0xffff)).then_some(())?;
                once(&mut self.buttons, ())?;
            }
            ("view", [at, three @ ..]) if three.len() == 3 => {
                self.changes_at(at)?;
                three.iter().all(|v| within(v, 0, 4096).is_some()).then_some(())?;
                self.views += 1;
            }
            _ => return None,
        }
        Some(())
    }
    /// All is there that the game needs before the first step.
    pub fn can_begin(&self) -> bool {
        self.place.is_some() && self.kind.is_some() && self.made.is_some() && self.can_start()
    }
    fn can_start(&self) -> bool {
        self.seed.is_some() && self.player.is_some() && self.buttons.is_some() && self.views > 0 && self.sets > 0
    }
    pub fn steps(&self) -> u32 {
        self.keys
    }
    pub fn place(&self) -> Option<(u8, u8)> {
        self.place
    }
    /// What changes on the way: a few times, not in each step.
    fn changes_at(&self, at: &str) -> Option<()> {
        (count(at)? <= MOST_STEPS && self.views + self.sets < 1000).then_some(())
    }
    fn whole(self) -> Option<Run> {
        let steps = self.steps?;
        let (level, stage) = self.place?;
        (self.kind.is_some() && self.can_start()).then_some(())?;
        (self.keys == steps && self.looks <= steps).then_some(())?;
        (self.sums == steps / CHECK).then_some(())?;
        Some(Run { level, stage, rules: self.rules?, steps, made: self.made? })
    }
}

/// A run for tests, here and in the other parts.
#[doc(hidden)]
pub fn sample(steps: u32, rules: &str) -> String {
    format!(
        "skullmonkeys replay 1\nmade abc123-dirty\nstage 2 1\nkind 1\nrules {rules}\nsteps {steps}\nseed 00000001\nplayer {}\n\
         buttons 40 20 80\nview 0 53 0 53\nset 0 classic 0 wide 1\nk {steps} 2000 0\n{}p 8208902 0 0 10000\ng {steps} -3 0\n",
        "00".repeat(64),
        "s da1e2790 aa51171d 41061027\n".repeat((steps / 50) as usize)
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_run_is_read() {
        let run = read(sample(400, "klassic").as_bytes()).unwrap();
        assert_eq!(run, Run { level: 2, stage: 1, rules: "klassic".into(), steps: 400, made: "abc123-dirty".into() });
    }

    #[test]
    fn what_is_wrong_is_refused() {
        let good = sample(400, "klassic");
        for (from, to) in [
            ("replay 1", "replay 2"),
            ("stage 2 1", "stage 29 1"),
            ("stage 2 1", "stage 2 0"),
            ("stage 2 1\n", ""),
            ("stage 2 1", "stage 2 1\nstage 2 2"),
            ("rules klassic", "rules ../../x"),
            ("rules klassic", "rules a/b"),
            ("rules klassic", "rules "),
            ("rules klassic", "rules test"),
            ("steps 400", "steps 399"),
            ("steps 400", "steps 0"),
            ("steps 400", "steps 4294967696"),
            ("k 400 2000 0", "k 400 12000 0"),
            ("k 400 2000 0", "k 400 2000"),
            ("k 400 2000 0", "k 4294967295 0 0\nk 401 0 0"),
            ("g 400 -3 0", "g 401 -3 0"),
            ("g 400 -3 0", "g +400 -3 0"),
            ("p 8208902 0", "p 8208902 -1"),
            ("player 00", "player 0"),
            ("buttons 40", "buttons \u{e9}"),
            ("set 0 classic 0", "set 0 a%n"),
            ("made abc", "made a/b"),
            ("view 0 53", "view 0 -53"),
            ("s da1e2790 aa51171d 41061027\n", ""),
            ("seed 00000001", "seed 00000001\r"),
            ("kind 1", "kind 1\nwhat 1"),
        ] {
            let bad = good.replacen(from, to, 1);
            assert_ne!(good, bad, "{from}");
            assert!(read(bad.as_bytes()).is_err(), "{from} -> {to}");
        }
        assert!(read(format!("{good}set 0 {}\n", "a".repeat(MOST_LINE)).as_bytes()).is_err());
        assert!(read(format!("{good}{}", "view 0 0 0 0\n".repeat(1001)).as_bytes()).is_err());
        assert!(read(&vec![b'k'; MOST_BYTES + 1]).is_err());
        assert!(read(b"").is_err());
    }

    /// Whatever comes, it is refused and does not stop the server.
    #[test]
    fn damaged_runs_do_no_harm() {
        let good = sample(400, "klassic").into_bytes();
        let mut seed = 1u32;
        let mut next = |most: usize| {
            seed = seed.wrapping_mul(1103515245).wrapping_add(12345);
            (seed >> 8) as usize % most
        };
        for _ in 0..50_000 {
            let mut bad = good.clone();
            for _ in 0..=next(4) {
                let at = next(bad.len());
                match next(3) {
                    0 => bad[at] = next(256) as u8,
                    1 => bad.truncate(at.max(1)),
                    _ => {
                        let part = bad[at..(at + next(40)).min(bad.len())].to_vec();
                        bad.splice(at..at, part);
                    }
                }
            }
            if let Ok(run) = read(&bad) {
                assert!(place_ok(run.level, run.stage) && rules_ok(&run.rules) && run.steps <= MOST_STEPS);
            }
        }
    }
}
