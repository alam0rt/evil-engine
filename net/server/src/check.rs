//! Plays the runs again with the game itself. What a client says can be made up, a run that the game plays
//! to the same end cannot be made up so easily. It needs a disc, so it can be another computer's
//! job, or nobody's: then runs stay "waiting".
use crate::store::{Checked, Store};
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::time::{Duration, Instant};

const MOST_TIME: Duration = Duration::from_secs(300);

pub struct Checker {
    pub game: PathBuf,
    /// The disc, as the game takes it on its command line.
    pub disc: Option<PathBuf>,
    /// A folder for the game: its settings and the run. Nothing of the one who runs this.
    pub folder: PathBuf,
}

impl Checker {
    fn command(&self) -> Command {
        let mut game = Command::new(&self.game);
        game.env_clear().current_dir(&self.folder).stdin(Stdio::null()).stderr(Stdio::null());
        for name in ["HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME"] {
            game.env(name, &self.folder);
        }
        game
    }
    pub fn version(&self) -> std::io::Result<String> {
        let said = self.command().arg("--version").output()?;
        Ok(String::from_utf8_lossy(&said.stdout).trim().to_string())
    }
    fn check(&self, version: &str, made: &str, text: &[u8]) -> std::io::Result<Checked> {
        let path = self.folder.join("run.replay");
        std::fs::write(&path, text)?;
        let said = self.folder.join("said");
        let mut game = self.command();
        game.arg("--verify").arg(&path).args(&self.disc).stdout(std::fs::File::create(&said)?);
        let code = wait(game.spawn()?)?;
        let answer = judge(code, &std::fs::read_to_string(&said).unwrap_or_default(), made == version);
        if answer.is_none() {
            eprintln!("the game could not play it (exit {code:?}): is there a disc, and does it run here?");
        }
        Ok(answer.unwrap_or(Checked::Other))
    }
    /// One run, if there is one that waits.
    pub fn next(&self, store: &mut Store, version: &str) -> Result<bool, String> {
        let Some(run) = store.waiting().map_err(|e| format!("{e:?}"))? else { return Ok(false) };
        let checked = self.check(version, &run.made, &run.text).map_err(|e| format!("{}: {e}", self.game.display()))?;
        println!("{} {checked:?}", run.id);
        store.set_checked(&run.id, checked).map_err(|e| e.to_string())?;
        Ok(true)
    }
}

/// Only what the game says counts. If it says nothing, it may be the fault of this computer: None.
fn judge(code: Option<i32>, said: &str, same_version: bool) -> Option<Checked> {
    let says = |what: &str| said.lines().any(|l| l.starts_with(what));
    match code {
        // One in which he only stands about is the quickest of all.
        Some(0) if says("TRUE:") && says("finished no") => Some(Checked::False),
        Some(0) if says("TRUE:") && says("finished yes") => Some(Checked::True),
        Some(1) if says("NOT TRUE:") && same_version => Some(Checked::False),
        // Another version may come out another way without anybody having lied.
        Some(1) if says("NOT TRUE:") => Some(Checked::Other),
        _ => None,
    }
}

/// None = it crashed, or took too long.
fn wait(mut game: Child) -> std::io::Result<Option<i32>> {
    let began = Instant::now();
    loop {
        if let Some(status) = game.try_wait()? {
            return Ok(status.code());
        }
        if began.elapsed() > MOST_TIME {
            game.kill()?;
            game.wait()?;
            return Ok(None);
        }
        std::thread::sleep(Duration::from_millis(50));
    }
}

pub fn run(store: &mut Store, checker: &Checker, again: bool) -> Result<(), String> {
    std::fs::create_dir_all(&checker.folder).map_err(|e| format!("{}: {e}", Path::new(&checker.folder).display()))?;
    let version = checker.version().map_err(|e| format!("{}: {e}", checker.game.display()))?;
    println!("checking with {version}");
    store.check_others_again().map_err(|e| e.to_string())?;
    loop {
        while checker.next(store, &version)? {}
        if !again {
            return Ok(());
        }
        std::thread::sleep(Duration::from_secs(10));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_the_game_says_what_is_false() {
        let (yes, no) = ("finished yes\nTRUE: the same in all 8 sums\n", "finished yes\nNOT TRUE: another game from step 50 on\n");
        assert_eq!(judge(Some(0), yes, true), Some(Checked::True));
        assert_eq!(judge(Some(0), yes, false), Some(Checked::True));
        assert_eq!(judge(Some(1), no, true), Some(Checked::False));
        assert_eq!(judge(Some(1), no, false), Some(Checked::Other));
        assert_eq!(judge(Some(0), "finished no\nTRUE: the same\n", true), Some(Checked::False));
        for (code, said) in [
            (Some(0), "TRUE: a version that does not say if it was finished\n"),
            (Some(1), ""),
            (Some(0), ""),
            (Some(2), yes),
            (None, no),
            (None, ""),
        ] {
            assert_eq!(judge(code, said, true), None);
        }
    }
}
