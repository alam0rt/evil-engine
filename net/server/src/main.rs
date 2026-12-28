//! Shares runs between the players of Evil Engine. README.md says how to run it.
mod check;
mod limit;
mod pages;
mod store;
#[cfg(test)]
mod tests;
mod web;

use std::net::SocketAddr;
use std::path::PathBuf;
use std::process::ExitCode;
use store::Store;

const HELP: &str = "evil-server [--data FILE] COMMAND
  serve [--listen ADDRESS] [--proxy] [--most-mb N]   127.0.0.1:8026, 2048 MB
                                 --proxy: another server is before it, which adds X-Forwarded-For
  check GAME [--disc FILE] [--folder FOLDER] [--stay]
                                 plays the runs that wait with the game and says if they are true
  remove RUN                     takes a run away
  forget NAME                    takes a player away, with all their runs
  block NAME, unblock NAME       a player's runs are not shown, and no more are taken
FILE is evil-server.db if nothing else is said.";

fn main() -> ExitCode {
    match command(std::env::args().skip(1).collect()) {
        Ok(()) => ExitCode::SUCCESS,
        Err(why) => {
            eprintln!("{why}");
            ExitCode::FAILURE
        }
    }
}

fn take(args: &mut Vec<String>, name: &str) -> Result<Option<String>, String> {
    let Some(at) = args.iter().position(|a| a == name) else { return Ok(None) };
    args.remove(at);
    if at < args.len() { Ok(Some(args.remove(at))) } else { Err(format!("{name} what?")) }
}
fn flag(args: &mut Vec<String>, name: &str) -> bool {
    let at = args.iter().position(|a| a == name);
    at.map(|at| args.remove(at)).is_some()
}

fn command(mut args: Vec<String>) -> Result<(), String> {
    let data = PathBuf::from(take(&mut args, "--data")?.unwrap_or("evil-server.db".into()));
    let listen = take(&mut args, "--listen")?.unwrap_or("127.0.0.1:8026".into());
    let most: i64 = take(&mut args, "--most-mb")?.unwrap_or("2048".into()).parse().map_err(|_| "--most-mb: not a number")?;
    let disc = take(&mut args, "--disc")?.map(PathBuf::from);
    let folder = take(&mut args, "--folder")?.map_or_else(|| std::env::temp_dir().join("evil-server-check"), PathBuf::from);
    let (proxy, stay) = (flag(&mut args, "--proxy"), flag(&mut args, "--stay"));
    let words: Vec<&str> = args.iter().map(String::as_str).collect();
    let open = || Store::open(&data, most.saturating_mul(1 << 20)).map_err(|e| format!("{}: {e}", data.display()));
    let found = |yes: rusqlite::Result<bool>| match yes {
        Ok(true) => Ok(()),
        Ok(false) => Err("there is none".to_string()),
        Err(e) => Err(e.to_string()),
    };
    match words.as_slice() {
        ["serve"] => serve(open()?, listen, proxy),
        ["check", game] => {
            let game = std::fs::canonicalize(game).map_err(|e| format!("{game}: {e}"))?;
            let disc = disc.map(|d| std::fs::canonicalize(&d).map_err(|e| format!("{}: {e}", d.display()))).transpose()?;
            check::run(&mut open()?, &check::Checker { game, disc, folder }, stay)
        }
        ["remove", id] => found(open()?.remove(id, None)),
        ["forget", name] => found(open()?.forget(name)),
        ["block", name] => found(open()?.block(name, true)),
        ["unblock", name] => found(open()?.block(name, false)),
        _ => Err(HELP.into()),
    }
}

#[tokio::main]
async fn serve(store: Store, listen: String, proxy: bool) -> Result<(), String> {
    let app = web::router(web::Shared::new(store, proxy));
    let listener = tokio::net::TcpListener::bind(&listen).await.map_err(|e| format!("{listen}: {e}"))?;
    println!("listening at {}", listener.local_addr().map_err(|e| e.to_string())?);
    axum::serve(listener, app.into_make_service_with_connect_info::<SocketAddr>()).with_graceful_shutdown(stop()).await.map_err(|e| e.to_string())
}

async fn stop() {
    let mut end = tokio::signal::unix::signal(tokio::signal::unix::SignalKind::terminate()).expect("signals");
    tokio::select! { _ = end.recv() => {}, _ = tokio::signal::ctrl_c() => {} }
}
