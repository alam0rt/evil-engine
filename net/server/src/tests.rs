//! The whole server, asked as the game asks it.
use crate::store::{Checked, Store};
use crate::web::{Shared, name_ok, remove_message, router, run_message, to_hex};
use axum::{Router, body::Body, http::Request};
use ed25519_dalek::{Signer, SigningKey};
use evil_run::sample;
use sha2::{Digest, Sha256};
use std::path::Path;
use std::sync::Arc;
use tower::ServiceExt;

struct Player {
    key: SigningKey,
    name: &'static str,
}
fn player(number: u8, name: &'static str) -> Player {
    Player { key: SigningKey::from_bytes(&[number; 32]), name }
}
fn server(most: i64) -> (Router, Arc<Shared>) {
    let shared = Shared::new(Store::open(Path::new(":memory:"), most).unwrap(), true);
    (router(shared.clone()), shared)
}
fn id_of(text: &str) -> String {
    to_hex(&Sha256::digest(text))
}
async fn ask(app: &Router, method: &str, path: &str, headers: &[(&str, String)], body: String) -> (u16, String) {
    let mut request = Request::builder().method(method).uri(path).header("x-forwarded-for", "10.0.0.1, 192.0.2.7");
    for (name, value) in headers {
        request = request.header(*name, value);
    }
    let answer = app.clone().oneshot(request.body(Body::from(body)).unwrap()).await.unwrap();
    let code = answer.status().as_u16();
    (code, String::from_utf8(axum::body::to_bytes(answer.into_body(), 1 << 22).await.unwrap().to_vec()).unwrap())
}
fn headers(who: &Player, message: &str) -> Vec<(&'static str, String)> {
    vec![
        ("x-evil-name", who.name.into()),
        ("x-evil-key", to_hex(who.key.verifying_key().as_bytes())),
        ("x-evil-signature", to_hex(&who.key.sign(message.as_bytes()).to_bytes())),
    ]
}
async fn send(app: &Router, who: &Player, text: &str) -> (u16, String) {
    ask(app, "POST", "/v1/runs", &headers(who, &run_message(who.name, &id_of(text))), text.into()).await
}
async fn board(app: &Router) -> Vec<(u32, String, String)> {
    let (code, text) = ask(app, "GET", "/v1/board/2/1/klassic", &[], String::new()).await;
    assert_eq!(code, 200);
    let rows: Vec<_> = text.lines().skip(1).map(|l| l.splitn(7, ' ').collect::<Vec<_>>()).collect();
    assert_eq!(text.lines().next().unwrap(), format!("board {}", rows.len()));
    rows.iter().map(|r| (r[2].parse().unwrap(), r[3].to_string(), r[6].to_string())).collect()
}

#[tokio::test]
async fn runs_are_shared() {
    let (app, shared) = server(1 << 30);
    let (one, two) = (player(1, "Klaymen"), player(2, "Joe Head"));
    let (slow, quick, other) = (sample(500, "klassic"), sample(400, "klassic"), sample(450, "klassic"));
    assert_eq!(send(&app, &one, &slow).await, (201, format!("kept {}\n", id_of(&slow))));
    assert_eq!(send(&app, &one, &quick).await.0, 201);
    assert_eq!(send(&app, &one, &slow).await.0, 200); // not kept
    assert_eq!(send(&app, &two, &other).await.0, 201);
    assert_eq!(send(&app, &two, &quick).await.0, 200); // it is the other's
    let row = |steps, checked: &str, name: &str| (steps, checked.to_string(), name.to_string());
    assert_eq!(board(&app).await, [row(400, "waiting", "Klaymen"), row(450, "waiting", "Joe Head")]);

    let path = |text: &str| format!("/v1/runs/{}", id_of(text));
    assert_eq!(ask(&app, "GET", &path(&quick), &[], String::new()).await, (200, quick.clone()));
    assert_eq!(ask(&app, "GET", &path(&slow), &[], String::new()).await.0, 404);

    // What is found to be false is gone, and a slower one can take its place.
    shared.store.lock().unwrap().set_checked(&id_of(&quick), Checked::False).unwrap();
    shared.store.lock().unwrap().set_checked(&id_of(&other), Checked::True).unwrap();
    assert_eq!(board(&app).await, [row(450, "true", "Joe Head")]);
    assert_eq!(ask(&app, "GET", &path(&quick), &[], String::new()).await.0, 404);
    assert_eq!(send(&app, &one, &slow).await.0, 201);

    // Only one's own can be taken away.
    let message = remove_message(&id_of(&other));
    assert_eq!(ask(&app, "DELETE", &path(&other), &headers(&one, &message), String::new()).await.0, 404);
    assert_eq!(ask(&app, "DELETE", &path(&other), &headers(&two, &remove_message(&id_of(&slow))), String::new()).await.0, 401);
    assert_eq!(ask(&app, "DELETE", &path(&other), &headers(&two, &message), String::new()).await.0, 200);
    assert_eq!(board(&app).await, [row(500, "waiting", "Klaymen")]);
    assert!(shared.store.lock().unwrap().block("klaymen", true).unwrap());
    assert!(board(&app).await.is_empty());
    assert_eq!(send(&app, &one, &quick).await.0, 403);
}

#[tokio::test]
async fn nobody_can_be_somebody_else() {
    let (app, _) = server(1 << 30);
    let (one, two) = (player(1, "Klaymen"), player(2, "KLAYMEN"));
    let text = sample(400, "klassic");
    assert_eq!(send(&app, &one, &text).await.0, 201);
    assert_eq!(send(&app, &two, &sample(300, "klassic")).await.0, 409);
    let good = headers(&one, &run_message("Klaymen", &id_of(&text)));
    let post = async |headers: &[(&str, String)], body: &str| ask(&app, "POST", "/v1/runs", headers, body.into()).await.0;
    assert_eq!(post(&good, &text).await, 200);
    assert_eq!(post(&good, &sample(350, "klassic")).await, 401); // another body
    for (at, value) in
        [(0, "Somebody".to_string()), (1, to_hex(two.key.verifying_key().as_bytes())), (1, "00".repeat(32)), (2, "00".repeat(64)), (2, "zz".into())]
    {
        let mut bad = good.clone();
        bad[at].1 = value;
        assert_eq!(post(&bad, &text).await, 401, "{:?}", bad[at]);
    }
    assert_eq!(post(&good[..2], &text).await, 400);
}

#[tokio::test]
async fn what_is_too_much_is_refused() {
    let (app, _) = server(1 << 30);
    let one = player(1, "Klaymen");
    assert_eq!(send(&app, &one, "rubbish").await.0, 422);
    assert_eq!(send(&app, &one, &"k".repeat((1 << 20) + 1)).await.0, 413);
    for path in [
        "/v1/runs/x",
        "/v1/runs/..%2f..%2fetc",
        "/v1/board/2/1/..%2fx",
        "/v1/board/99/1/klassic",
        "/x",
        "/rules/..%2fx",
        "/stage/99/1/klassic",
        "/stage/x/1/klassic",
        "/stage/2/1/%3Cb%3E",
        "/player/%3Cb%3E",
        "/player/Nobody",
    ] {
        assert_eq!(ask(&app, "GET", path, &[], String::new()).await.0, 404, "{path}");
    }
    let mut last = 0;
    for _ in 0..40 {
        last = send(&app, &one, "rubbish").await.0;
    }
    assert_eq!(last, 429);
    let (full, _) = server(1000);
    assert_eq!(send(&full, &one, &sample(400, "klassic")).await.0, 507);
}

#[test]
fn names() {
    for good in ["Klaymen", "Joe-Head Joe", "x_1"] {
        assert!(name_ok(good), "{good}");
    }
    for bad in ["", "a", " ab", "a  b", "..", "<b>", "a\nb", "\u{e9}t\u{e9}", "12345678901234567"] {
        assert!(!name_ok(bad), "{bad}");
    }
}

/// A quicker run takes nobody's place before it is known to be true, not even that of the same player.
#[tokio::test]
async fn only_what_is_true_is_ranked() {
    let (app, shared) = server(1 << 30);
    let (one, two) = (player(1, "Klaymen"), player(2, "Joe Head"));
    let set = |text: &str, how| shared.store.lock().unwrap().set_checked(&id_of(text), how).unwrap();
    let table = async || ask(&app, "GET", "/v1/ranked/klassic", &[], String::new()).await.1;
    let places = async || {
        let text = ask(&app, "GET", "/v1/board/2/1/klassic", &[], String::new()).await.1;
        text.lines().skip(1).map(|l| l.split(' ').take(4).collect::<Vec<_>>().join(" ")).collect::<Vec<_>>()
    };
    let (first, theirs, better) = (sample(800, "klassic"), sample(400, "klassic"), sample(200, "klassic"));
    assert_eq!(send(&app, &one, &first).await.0, 201);
    assert_eq!(table().await, "ranked 0\n");
    set(&first, Checked::True);
    assert_eq!(send(&app, &two, &theirs).await.0, 201);
    assert_eq!(places().await, ["run 1 800 true", "run 0 400 waiting"]);
    assert_eq!(table().await, "ranked 1\nplayer 1 100 1 Klaymen\n");
    set(&theirs, Checked::True);
    assert_eq!(table().await, "ranked 2\nplayer 1 100 1 Joe Head\nplayer 2 50 1 Klaymen\n");

    assert_eq!(send(&app, &one, &better).await.0, 201);
    assert_eq!(places().await, ["run 1 400 true", "run 2 800 true", "run 0 200 waiting"]);
    set(&better, Checked::False);
    assert_eq!(places().await, ["run 1 400 true", "run 2 800 true"]);
    let again = sample(250, "klassic");
    assert_eq!(send(&app, &one, &again).await.0, 201);
    set(&again, Checked::True);
    assert_eq!(places().await, ["run 1 250 true", "run 2 400 true"]);
    assert_eq!(send(&app, &one, &sample(300, "klassic")).await.0, 200); // not as quick as the true one
    assert_eq!(table().await, "ranked 2\nplayer 1 100 1 Klaymen\nplayer 2 62 1 Joe Head\n");
    // Equal points are an equal place, and somebody who is blocked sets no time for the others.
    let elsewhere = sample(100, "klassic").replace("stage 2 1", "stage 2 2");
    assert_eq!(send(&app, &two, &elsewhere).await.0, 201);
    set(&elsewhere, Checked::True);
    shared.store.lock().unwrap().block("klaymen", true).unwrap();
    assert_eq!(table().await, "ranked 1\nplayer 1 200 2 Joe Head\n");
    assert_eq!(ask(&app, "GET", "/v1/ranked/..%2fx", &[], String::new()).await.0, 404);
}

#[tokio::test]
async fn pages_show_what_is_true() {
    let (app, shared) = server(1 << 30);
    let (one, two) = (player(1, "Klaymen"), player(2, "Joe Head"));
    let set = |text: &str, how| shared.store.lock().unwrap().set_checked(&id_of(text), how).unwrap();
    let page = async |path: &str| ask(&app, "GET", path, &[], String::new()).await;
    assert!(page("/").await.1.contains("Nobody has a place"));
    let (slow, quick) = (sample(3075, "klassic"), sample(2500, "klassic"));
    assert_eq!(send(&app, &one, &slow).await.0, 201);
    assert_eq!(send(&app, &two, &quick).await.0, 201);
    set(&slow, Checked::True);
    let home = page("/").await.1;
    assert!(home.contains("1:01.50") && !home.contains("/player/Joe"), "{home}");
    let stage = page("/stage/2/1/klassic").await.1;
    assert!(stage.contains("<td>not checked yet</td><td><a href=\"/player/Joe%20Head\">Joe Head</a></td><td>0:50.00</td>"), "{stage}");
    assert!(stage.contains("<b>0:48.88</b>") && stage.contains("<h1>Science Center 1</h1>"), "{stage}");
    assert!(page("/player/Joe%20Head").await.1.contains("<td>not checked yet</td><td>0:50.00</td>"));
    set(&quick, Checked::True);
    assert!(page("/player/klaymen").await.1.contains("<td>2</td><td>1:01.50</td>"));
    assert!(page("/player/Joe%20Head").await.1.contains("<td>1</td><td>0:50.00</td>"));
    assert!(
        page("/rules/klassic").await.1.contains("<td>0:50.00</td><td><a href=\"/player/Joe%20Head\">Joe Head</a></td><td>0:48.88</td><td>2</td>")
    );
    assert!(!page("/rules/reskullpted").await.1.contains("0:48.88")); // played under other rules
    for path in ["/", "/stage/2/1/klassic", "/player/Klaymen", "/x"] {
        assert!(!page(path).await.1.contains("<script"));
    }

    // Who is blocked is on no page, and who is forgotten can come again.
    shared.store.lock().unwrap().block("Joe Head", true).unwrap();
    assert_eq!(page("/player/Joe%20Head").await.0, 404);
    assert!(!page("/").await.1.contains("/player/Joe"));
    assert!(page("/player/Klaymen").await.1.contains("<td>1</td><td>1:01.50</td>"));
    assert!(shared.store.lock().unwrap().forget("klaymen").unwrap());
    assert!(!shared.store.lock().unwrap().forget("klaymen").unwrap());
    assert_eq!(page("/player/Klaymen").await.0, 404);
    assert_eq!(send(&app, &one, &slow).await.0, 201);
    assert!(shared.store.lock().unwrap().forget("joe head").unwrap());
    assert_eq!(send(&app, &two, &quick).await.0, 403); // still blocked
}

#[test]
fn how_things_are_written() {
    use crate::pages::{day, plain, time};
    assert_eq!(plain("<b a='\"'>&"), "&lt;b a=&#39;&quot;&#39;&gt;&amp;");
    assert_eq!([time(0), time(49), time(2999), time(3000), time(180_001)], ["0:00.00", "0:00.98", "0:59.98", "1:00.00", "60:00.02"]);
    assert_eq!([day(0), day(951_782_399), day(951_782_400), day(1_798_416_000)], ["1970-01-01", "2000-02-28", "2000-02-29", "2026-12-28"]);
}
