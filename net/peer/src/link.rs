//! Lines to and from another player.
use crate::words::MOST_LINE;
use iroh::endpoint::{Connection, RecvStream, SendStream};
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader};
use tokio::sync::mpsc;

pub struct Lines(BufReader<RecvStream>);
impl Lines {
    pub fn new(from: RecvStream) -> Self {
        Lines(BufReader::new(from))
    }
    /// What comes after the last line, if it is exactly so long.
    pub async fn rest(self, size: usize) -> Option<Vec<u8>> {
        let mut all = Vec::new();
        self.0.take(size as u64 + 1).read_to_end(&mut all).await.ok()?;
        (all.len() == size).then_some(all)
    }
    /// None = that was all, or it is not as our program writes it.
    pub async fn next(&mut self) -> Option<String> {
        let mut line = Vec::new();
        loop {
            let there = self.0.fill_buf().await.ok()?;
            if there.is_empty() {
                return None;
            }
            let end = there.iter().position(|c| *c == b'\n');
            let part = &there[..end.unwrap_or(there.len())];
            if line.len() + part.len() > MOST_LINE || !part.iter().all(|c| (b' '..=b'~').contains(c)) {
                return None;
            }
            line.extend_from_slice(part);
            let used = part.len() + usize::from(end.is_some());
            self.0.consume(used);
            if end.is_some() {
                return String::from_utf8(line).ok();
            }
        }
    }
}

pub async fn write(to: &mut SendStream, line: &str) -> Option<()> {
    to.write_all(line.as_bytes()).await.ok()?;
    AsyncWriteExt::write_all(to, b"\n").await.ok()
}

/// What waits to be sent to one player. Who does not take it in time is let go: nobody waits for them.
#[derive(Clone)]
pub struct Out(mpsc::Sender<String>);
impl Out {
    pub fn new(mut to: SendStream, link: Connection) -> Self {
        let (out, mut lines) = mpsc::channel::<String>(256);
        tokio::spawn(async move {
            while let Some(line) = lines.recv().await {
                if write(&mut to, &line).await.is_none() {
                    break;
                }
            }
            // The last words are to arrive before the connection ends.
            let _ = to.finish();
            let _ = tokio::time::timeout(std::time::Duration::from_secs(2), to.stopped()).await;
            link.close(0u32.into(), b"");
        });
        Out(out)
    }
    /// false = that player is gone, or too slow.
    pub fn say(&self, line: String) -> bool {
        self.0.try_send(line).is_ok()
    }
    /// For one who watches: as fast as they take it.
    pub async fn wait_say(&self, line: String) -> bool {
        self.0.send(line).await.is_ok()
    }
}
