//! The whole server, asked as the game asks it.
use crate::run::tests::sample;
use crate::store::{Checked, Store};
use crate::web::{Shared, name_ok, remove_message, router, run_message, to_hex};
use axum::{Router, body::Body, http::Request};
use ed25519_dalek::{Signer, SigningKey};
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
    for path in ["/v1/runs/x", "/v1/runs/..%2f..%2fetc", "/v1/board/2/1/..%2fx", "/v1/board/99/1/klassic", "/"] {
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
