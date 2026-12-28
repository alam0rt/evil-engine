//! What the game asks for, in lines of plain text as in its own files, and the pages for people (`pages.rs`).
use crate::limit::Limits;
use crate::pages;
use crate::store::{Checked, Kept, Ranked, Refused, Store, checked_name};
use axum::{
    Router,
    body::Bytes,
    extract::{ConnectInfo, Path, Request, State},
    http::{HeaderMap, HeaderName, HeaderValue, StatusCode, header},
    middleware::{self, Next},
    response::{Html, IntoResponse, Response},
    routing::{get, post},
};
use ed25519_dalek::{Signature, VerifyingKey};
use evil_run as run;
use sha2::{Digest, Sha256};
use std::net::{IpAddr, SocketAddr};
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use tokio::sync::Semaphore;
use tower_http::{limit::RequestBodyLimitLayer, timeout::RequestBodyTimeoutLayer};

type Answer = (StatusCode, String);
const AT_ONCE: usize = 64;
/// No script, no picture, nothing of others: only our own style.
const CONTENT: &str = "default-src 'none'; style-src 'self'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'";

pub struct Shared {
    pub store: Mutex<Store>,
    pub limits: Mutex<Limits>,
    /// There is a proxy before it, which says who asks.
    pub proxy: bool,
    room: Semaphore,
}
impl Shared {
    pub fn new(store: Store, proxy: bool) -> Arc<Shared> {
        Arc::new(Shared { store: Mutex::new(store), limits: Mutex::new(Limits::default()), proxy, room: Semaphore::new(AT_ONCE) })
    }
}

pub fn router(shared: Arc<Shared>) -> Router {
    Router::new()
        .route("/v1/health", get(|| async { "evil-server 1\n" }))
        .route("/v1/runs", post(send))
        .route("/v1/runs/{id}", get(fetch).delete(remove))
        .route("/v1/board/{level}/{stage}/{rules}", get(board))
        .route("/v1/ranked/{rules}", get(ranked))
        .route("/", get(async |shared| home_page(shared, Path("klassic".into())).await))
        .route("/rules/{rules}", get(home_page))
        .route("/stage/{level}/{stage}/{rules}", get(stage_page))
        .route("/player/{name}", get(player_page))
        .route("/style.css", get(|| async { ([(header::CONTENT_TYPE, "text/css; charset=utf-8")], pages::STYLE) }))
        .layer(RequestBodyLimitLayer::new(run::MOST_BYTES))
        .layer(RequestBodyTimeoutLayer::new(Duration::from_secs(20)))
        .layer(middleware::from_fn_with_state(shared.clone(), guard))
        .with_state(shared)
}

/// Who asks: only the last address in the list is from our proxy, those before it can be made up.
fn asker(shared: &Shared, request: &Request) -> Option<IpAddr> {
    if shared.proxy {
        let said = request.headers().get_all("x-forwarded-for").iter().next_back()?.to_str().ok()?;
        return said.rsplit(',').next()?.trim().parse().ok();
    }
    request.extensions().get::<ConnectInfo<SocketAddr>>().map(|c| c.0.ip())
}

async fn guard(State(shared): State<Arc<Shared>>, request: Request, next: Next) -> Response {
    let Some(who) = asker(&shared, &request) else {
        return refuse(StatusCode::BAD_REQUEST, "who is asking?").into_response();
    };
    let writes = request.method() != "GET" && request.method() != "HEAD";
    if !lock(&shared.limits).allows(who, writes) {
        return (StatusCode::TOO_MANY_REQUESTS, [(header::RETRY_AFTER, "60")], "too often, wait a minute\n").into_response();
    }
    let Ok(_place) = shared.room.try_acquire() else {
        return (StatusCode::SERVICE_UNAVAILABLE, [(header::RETRY_AFTER, "5")], "busy\n").into_response();
    };
    let mut answer = next.run(request).await;
    let headers = answer.headers_mut();
    headers.insert(header::X_CONTENT_TYPE_OPTIONS, HeaderValue::from_static("nosniff"));
    headers.insert(header::CONTENT_SECURITY_POLICY, HeaderValue::from_static(CONTENT));
    headers.insert(header::REFERRER_POLICY, HeaderValue::from_static("no-referrer"));
    headers.insert(HeaderName::from_static("cross-origin-resource-policy"), HeaderValue::from_static("same-origin"));
    answer
}

/// A thread that failed with it leaves nothing half done: SQLite takes back what was not finished.
fn lock<T>(of: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    of.lock().unwrap_or_else(|e| e.into_inner())
}
fn refuse(code: StatusCode, why: &str) -> Answer {
    (code, format!("{why}\n"))
}
fn broken(why: impl std::fmt::Display) -> Answer {
    eprintln!("error: {why}");
    refuse(StatusCode::INTERNAL_SERVER_ERROR, "something is wrong with the server")
}
async fn with_store<T: Send + 'static>(shared: Arc<Shared>, work: impl FnOnce(&mut Store) -> T + Send + 'static) -> Result<T, Answer> {
    tokio::task::spawn_blocking(move || work(&mut lock(&shared.store))).await.map_err(broken)
}

pub fn to_hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}
fn from_hex<const N: usize>(text: &str) -> Option<[u8; N]> {
    let mut out = [0; N];
    if text.len() != 2 * N || !text.bytes().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c)) {
        return None;
    }
    for (i, byte) in out.iter_mut().enumerate() {
        *byte = u8::from_str_radix(&text[2 * i..2 * i + 2], 16).ok()?;
    }
    Some(out)
}
pub fn name_ok(name: &str) -> bool {
    (2..=16).contains(&name.len())
        && name.bytes().all(|c| c.is_ascii_alphanumeric() || b" _-.".contains(&c))
        && name.trim() == name
        && !name.contains("  ")
        && name.bytes().any(|c| c.is_ascii_alphanumeric())
}

/// What is signed. The first line says what for, so that a signature is good for nothing else.
pub fn run_message(name: &str, id: &str) -> String {
    format!("evil-engine run 1\n{name}\n{id}\n")
}
pub fn remove_message(id: &str) -> String {
    format!("evil-engine remove 1\n{id}\n")
}

fn said<'a>(headers: &'a HeaderMap, name: &str) -> Result<&'a str, Answer> {
    headers.get(name).and_then(|v| v.to_str().ok()).ok_or_else(|| refuse(StatusCode::BAD_REQUEST, &format!("{name} is missing")))
}
/// The key of a player, if it is theirs.
fn signed(headers: &HeaderMap, message: &str) -> Result<String, Answer> {
    let wrong = || refuse(StatusCode::UNAUTHORIZED, "the signature is not right");
    let key = said(headers, "x-evil-key")?;
    let signature = from_hex::<64>(said(headers, "x-evil-signature")?).ok_or_else(wrong)?;
    let verifying = from_hex::<32>(key).and_then(|k| VerifyingKey::from_bytes(&k).ok()).ok_or_else(wrong)?;
    verifying.verify_strict(message.as_bytes(), &Signature::from_bytes(&signature)).map_err(|_| wrong())?;
    Ok(key.to_string())
}

async fn send(State(shared): State<Arc<Shared>>, headers: HeaderMap, body: Bytes) -> Result<Answer, Answer> {
    let name = said(&headers, "x-evil-name")?.to_string();
    if !name_ok(&name) {
        return Err(refuse(StatusCode::BAD_REQUEST, "a name has 2 to 16 letters, digits, spaces or _ - ."));
    }
    let id = to_hex(&Sha256::digest(&body));
    let key = signed(&headers, &run_message(&name, &id))?;
    let run = run::read(&body).map_err(|why| refuse(StatusCode::UNPROCESSABLE_ENTITY, &why))?;
    let now = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |t| t.as_secs() as i64);
    let sent = id.clone();
    match with_store(shared, move |store| store.add(&key, &name, &sent, &run, &body, now)).await? {
        Ok(Kept::New) => Ok((StatusCode::CREATED, format!("kept {id}\n"))),
        Ok(Kept::Not) => Ok((StatusCode::OK, "there is a quicker one\n".into())),
        Err(Refused::NameTaken) => Err(refuse(StatusCode::CONFLICT, "somebody else has this name")),
        Err(Refused::Blocked) => Err(refuse(StatusCode::FORBIDDEN, "not any more")),
        Err(Refused::TooMany) => Err(refuse(StatusCode::FORBIDDEN, "that are too many runs of one player")),
        Err(Refused::Full) => Err(refuse(StatusCode::INSUFFICIENT_STORAGE, "the server is full")),
        Err(Refused::Broken(why)) => Err(broken(why)),
    }
}

fn is_id(id: &str) -> Result<(), Answer> {
    from_hex::<32>(id).map(|_| ()).ok_or_else(|| refuse(StatusCode::NOT_FOUND, "no such run"))
}
async fn fetch(State(shared): State<Arc<Shared>>, Path(id): Path<String>) -> Result<Vec<u8>, Answer> {
    is_id(&id)?;
    match with_store(shared, move |store| store.text(&id)).await? {
        Ok(Some(text)) => Ok(text),
        Ok(None) => Err(refuse(StatusCode::NOT_FOUND, "no such run")),
        Err(why) => Err(broken(format!("{why:?}"))),
    }
}
async fn remove(State(shared): State<Arc<Shared>>, Path(id): Path<String>, headers: HeaderMap) -> Result<Answer, Answer> {
    is_id(&id)?;
    let key = signed(&headers, &remove_message(&id))?;
    let gone = with_store(shared, move |store| store.remove(&id, Some(&key))).await?.map_err(broken)?;
    if gone { Ok(refuse(StatusCode::OK, "removed")) } else { Err(refuse(StatusCode::NOT_FOUND, "no such run of yours")) }
}

/// A line for each: place, steps, whether it was checked, when it was sent, its number, and to the end the name. Only true
/// ones have a place; the others come after them, with 0.
async fn board(State(shared): State<Arc<Shared>>, Path((level, stage, rules)): Path<(u8, u8, String)>) -> Result<Answer, Answer> {
    if !run::place_ok(level, stage) || !run::rules_ok(&rules) {
        return Err(refuse(StatusCode::NOT_FOUND, "no such board"));
    }
    let rows = with_store(shared, move |store| store.board(level, stage, &rules)).await?.map_err(broken)?;
    let mut out = format!("board {}\n", rows.len());
    for (place, row) in rows.iter().enumerate() {
        let place = if row.checked == Checked::True as i64 { place + 1 } else { 0 };
        out += &format!("run {place} {} {} {} {} {}\n", row.steps, checked_name(row.checked), row.sent, row.id, row.name);
    }
    Ok((StatusCode::OK, out))
}

/// Equal points are an equal place.
pub fn places(rows: &[Ranked]) -> impl Iterator<Item = (usize, &Ranked)> {
    let mut before = (0, 0);
    rows.iter().enumerate().map(move |(at, row)| {
        if row.points != before.1 {
            before = (at + 1, row.points);
        }
        (before.0, row)
    })
}

/// All stages together, a line for each player: place, points, stages, and to the end the name.
async fn ranked(State(shared): State<Arc<Shared>>, Path(rules): Path<String>) -> Result<Answer, Answer> {
    if !run::rules_ok(&rules) {
        return Err(refuse(StatusCode::NOT_FOUND, "no such table"));
    }
    let rows = with_store(shared, move |store| store.ranked(&rules)).await?.map_err(broken)?;
    let mut out = format!("ranked {}\n", rows.len());
    for (place, row) in places(&rows) {
        out += &format!("player {place} {} {} {}\n", row.points, row.stages, row.name);
    }
    Ok((StatusCode::OK, out))
}

type Page = Result<Html<String>, Response>;
fn no_page() -> Response {
    (StatusCode::NOT_FOUND, Html(pages::nothing())).into_response()
}
async fn ask_store<T: Send + 'static>(
    shared: Arc<Shared>,
    work: impl FnOnce(&mut Store) -> rusqlite::Result<T> + Send + 'static,
) -> Result<T, Response> {
    with_store(shared, work).await.and_then(|r| r.map_err(broken)).map_err(IntoResponse::into_response)
}
/// Those to choose from: the two that the game begins with, the ones that are played, and what was asked for.
fn choices(store: &Store, rules: &str) -> rusqlite::Result<Vec<String>> {
    let mut all = vec!["klassic".to_string(), "reskullpted".to_string()];
    for one in store.rules()?.into_iter().chain([rules.to_string()]) {
        if !all.contains(&one) {
            all.push(one);
        }
    }
    Ok(all)
}

async fn home_page(State(shared): State<Arc<Shared>>, Path(rules): Path<String>) -> Page {
    if !run::rules_ok(&rules) {
        return Err(no_page());
    }
    ask_store(shared, move |s| Ok(Html(pages::home(&rules, &choices(s, &rules)?, &s.ranked(&rules)?, &s.best(&rules)?, &s.newest(&rules)?)))).await
}
async fn stage_page(State(shared): State<Arc<Shared>>, Path((level, stage, rules)): Path<(String, String, String)>) -> Page {
    let (Ok(level), Ok(stage)) = (level.parse(), stage.parse()) else { return Err(no_page()) };
    if !run::place_ok(level, stage) || !run::rules_ok(&rules) {
        return Err(no_page());
    }
    ask_store(shared, move |s| Ok(Html(pages::stage(level, stage, &rules, &choices(s, &rules)?, &s.board(level, stage, &rules)?)))).await
}
async fn player_page(State(shared): State<Arc<Shared>>, Path(name): Path<String>) -> Page {
    if !name_ok(&name) {
        return Err(no_page());
    }
    let found = ask_store(shared, move |s| s.player(&name)).await?;
    found.map(|(name, runs)| Html(pages::player(&name, &runs))).ok_or_else(no_page)
}
