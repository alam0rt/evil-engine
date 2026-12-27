//! The runs, in one SQLite file. Of each player the quickest is kept for each stage and its rules.
use crate::run::Run;
use flate2::{Compression, read::ZlibDecoder, write::ZlibEncoder};
use rusqlite::{Connection, OptionalExtension, Transaction, params};
use std::io::{Read, Write};
use std::path::Path;

pub const BOARD: usize = 100;
const MOST_OF_ONE: i64 = 500; // runs of one player

/// What the checker found out: `check.rs`.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Checked {
    #[allow(dead_code)] // what a run begins as in the table
    Waiting = 0,
    True = 1,
    False = 2,
    /// Made with another version of the game than the one that checks.
    Other = 3,
}
pub fn checked_name(number: i64) -> &'static str {
    match number {
        1 => "true",
        3 => "other",
        _ => "waiting",
    }
}

pub struct Row {
    pub id: String,
    pub name: String,
    pub steps: u32,
    pub checked: i64,
    pub sent: i64,
}
pub struct Pending {
    pub id: String,
    pub made: String,
    pub text: Vec<u8>,
}

#[derive(Debug)]
pub enum Refused {
    NameTaken,
    Blocked,
    TooMany,
    Full,
    Broken(String),
}
impl<E: std::error::Error> From<E> for Refused {
    fn from(e: E) -> Self {
        Refused::Broken(e.to_string())
    }
}
#[derive(Debug, PartialEq)]
pub enum Kept {
    New,
    /// There is one that is as quick or quicker.
    Not,
}

pub struct Store {
    db: Connection,
    most_bytes: i64,
}

impl Store {
    pub fn open(path: &Path, most_bytes: i64) -> rusqlite::Result<Store> {
        let db = Connection::open(path)?;
        db.busy_timeout(std::time::Duration::from_secs(10))?;
        db.pragma_update(None, "journal_mode", "WAL")?;
        db.pragma_update(None, "synchronous", "NORMAL")?;
        db.pragma_update(None, "foreign_keys", "ON")?;
        db.pragma_update(None, "trusted_schema", "OFF")?;
        let version: i64 = db.pragma_query_value(None, "user_version", |r| r.get(0))?;
        if version == 0 {
            db.execute_batch(
                "BEGIN IMMEDIATE;
                 CREATE TABLE IF NOT EXISTS players (
                     key TEXT PRIMARY KEY, name TEXT NOT NULL COLLATE NOCASE UNIQUE, blocked INTEGER NOT NULL DEFAULT 0) STRICT;
                 CREATE TABLE IF NOT EXISTS runs (
                     id TEXT PRIMARY KEY, player TEXT NOT NULL REFERENCES players (key), level INTEGER NOT NULL, stage INTEGER NOT NULL,
                     rules TEXT NOT NULL, steps INTEGER NOT NULL, made TEXT NOT NULL, sent INTEGER NOT NULL,
                     checked INTEGER NOT NULL DEFAULT 0, packed BLOB NOT NULL, UNIQUE (player, level, stage, rules)) STRICT;
                 CREATE INDEX IF NOT EXISTS board ON runs (level, stage, rules, steps, sent);
                 CREATE INDEX IF NOT EXISTS waiting ON runs (checked, sent);
                 PRAGMA user_version = 1;
                 COMMIT;",
            )?;
        }
        Ok(Store { db, most_bytes })
    }

    /// `key` has signed `text`. The name goes to the first key that asks for it.
    pub fn add(&mut self, key: &str, name: &str, id: &str, run: &Run, text: &[u8], now: i64) -> Result<Kept, Refused> {
        let mut packer = ZlibEncoder::new(Vec::new(), Compression::default());
        packer.write_all(text)?;
        let packed = packer.finish()?;
        let used: i64 = self.db.query_row(
            "SELECT (page_count - freelist_count) * page_size FROM pragma_page_count, pragma_freelist_count, pragma_page_size",
            [],
            |r| r.get(0),
        )?;
        if used + packed.len() as i64 > self.most_bytes {
            return Err(Refused::Full);
        }
        let db = self.db.transaction_with_behavior(rusqlite::TransactionBehavior::Immediate)?;
        player(&db, key, name)?;
        let there: Option<(String, u32, i64)> = db
            .query_row(
                "SELECT id, steps, checked FROM runs WHERE player = ?1 AND level = ?2 AND stage = ?3 AND rules = ?4",
                params![key, run.level, run.stage, run.rules],
                |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)),
            )
            .optional()?;
        // The same file from somebody else: it is theirs who sent it first.
        let known = db.query_row("SELECT 1 FROM runs WHERE id = ?1", [id], |_| Ok(())).optional()?.is_some();
        let kept = match there {
            _ if known => Kept::Not,
            Some((_, steps, checked)) if steps <= run.steps && checked != Checked::False as i64 => Kept::Not,
            Some((old, ..)) => {
                db.execute("DELETE FROM runs WHERE id = ?1", [old])?;
                Kept::New
            }
            None => {
                let many: i64 = db.query_row("SELECT count(*) FROM runs WHERE player = ?1", [key], |r| r.get(0))?;
                if many >= MOST_OF_ONE {
                    return Err(Refused::TooMany);
                }
                Kept::New
            }
        };
        if kept == Kept::New {
            db.execute(
                "INSERT INTO runs (id, player, level, stage, rules, steps, made, sent, packed) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)",
                params![id, key, run.level, run.stage, run.rules, run.steps, run.made, now, packed],
            )?;
        }
        db.commit()?;
        Ok(kept)
    }

    /// The quickest first. Those that were found to be false are not in it.
    pub fn board(&self, level: u8, stage: u8, rules: &str) -> rusqlite::Result<Vec<Row>> {
        let mut ask = self.db.prepare_cached(
            "SELECT id, name, steps, checked, sent FROM runs JOIN players ON key = player
             WHERE level = ?1 AND stage = ?2 AND rules = ?3 AND checked <> 2 AND NOT blocked ORDER BY steps, sent LIMIT ?4",
        )?;
        let row = |r: &rusqlite::Row| Ok(Row { id: r.get(0)?, name: r.get(1)?, steps: r.get(2)?, checked: r.get(3)?, sent: r.get(4)? });
        ask.query_map(params![level, stage, rules, BOARD as i64], row)?.collect()
    }

    pub fn text(&self, id: &str) -> Result<Option<Vec<u8>>, Refused> {
        let packed: Option<Vec<u8>> = self
            .db
            .query_row("SELECT packed FROM runs JOIN players ON key = player WHERE id = ?1 AND checked <> 2 AND NOT blocked", [id], |r| r.get(0))
            .optional()?;
        packed.map(|p| unpack(&p)).transpose()
    }

    /// `key`: only if it is theirs. None = whoever looks after the server.
    pub fn remove(&self, id: &str, key: Option<&str>) -> rusqlite::Result<bool> {
        Ok(self.db.execute("DELETE FROM runs WHERE id = ?1 AND (?2 IS NULL OR player = ?2)", params![id, key])? > 0)
    }

    pub fn block(&self, name: &str, blocked: bool) -> rusqlite::Result<bool> {
        Ok(self.db.execute("UPDATE players SET blocked = ?2 WHERE name = ?1", params![name, blocked])? > 0)
    }

    pub fn waiting(&self) -> Result<Option<Pending>, Refused> {
        let found: Option<(String, String, Vec<u8>)> = self
            .db
            .query_row("SELECT id, made, packed FROM runs WHERE checked = 0 ORDER BY sent LIMIT 1", [], |r| Ok((r.get(0)?, r.get(1)?, r.get(2)?)))
            .optional()?;
        found.map(|(id, made, packed)| Ok(Pending { id, made, text: unpack(&packed)? })).transpose()
    }

    pub fn set_checked(&self, id: &str, checked: Checked) -> rusqlite::Result<()> {
        self.db.execute("UPDATE runs SET checked = ?2 WHERE id = ?1", params![id, checked as i64]).map(|_| ())
    }

    /// After the game was changed: those of other versions get another chance.
    pub fn check_others_again(&self) -> rusqlite::Result<usize> {
        self.db.execute("UPDATE runs SET checked = 0 WHERE checked = 3", [])
    }
}

fn player(db: &Transaction, key: &str, name: &str) -> Result<(), Refused> {
    let there: Option<(String, bool)> =
        db.query_row("SELECT name, blocked FROM players WHERE key = ?1", [key], |r| Ok((r.get(0)?, r.get(1)?))).optional()?;
    if there.as_ref().is_some_and(|(_, blocked)| *blocked) {
        return Err(Refused::Blocked);
    }
    if there.is_some_and(|(old, _)| old == name) {
        return Ok(());
    }
    if db.query_row("SELECT 1 FROM players WHERE name = ?1 AND key <> ?2", [name, key], |_| Ok(())).optional()?.is_some() {
        return Err(Refused::NameTaken);
    }
    db.execute("INSERT INTO players (key, name) VALUES (?1, ?2) ON CONFLICT (key) DO UPDATE SET name = excluded.name", [key, name])?;
    Ok(())
}

fn unpack(packed: &[u8]) -> Result<Vec<u8>, Refused> {
    let mut text = Vec::new();
    ZlibDecoder::new(packed).take(crate::run::MOST_BYTES as u64).read_to_end(&mut text)?;
    Ok(text)
}
