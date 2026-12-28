//! The same tables for people: pages without a script. They ask for themselves again every half minute.
use crate::store::{Best, Checked, Mine, Ranked, Row, checked_name};
use std::fmt::Write;

pub const STYLE: &str = include_str!("style.css");
/// Level, stage and steps: written by tools/make_par.py.
const RECORDS: &str = include_str!("records.txt");
const STEPS: u32 = 50; // in a second
/// As the game calls them, in the order in which they are played.
const LEVELS: [(u8, &str); 25] = [
    (1, "Skullmonkey Gate"),
    (2, "Science Center"),
    (3, "Monkey Shrines"),
    (5, "The Amazing Drivey Finn"),
    (4, "Shriney Guard"),
    (6, "Hard Boiler"),
    (7, "Sno"),
    (8, "Skullmonkey Brand Hot Dog Factory"),
    (9, "Joe Head Joe"),
    (10, "Elevated Structure of Terror"),
    (11, "Ynt Death Garden"),
    (12, "Ynt Mines"),
    (13, "Ynt Weeds"),
    (14, "Ynt Eggs"),
    (15, "Glenn Yntis"),
    (16, "Monk Rushmore"),
    (17, "1970s"),
    (18, "Soar Head"),
    (19, "Shards"),
    (20, "Castle de los Muertos"),
    (21, "Monkey Mage"),
    (22, "The Incredible Drivey Runn"),
    (23, "Worm Graveyard"),
    (25, "Evil Engine 9"),
    (24, "Klogg"),
];

/// All that came from a player goes through this, also where the server has looked at it before.
pub fn plain(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    for c in text.chars() {
        match c {
            '&' => out += "&amp;",
            '<' => out += "&lt;",
            '>' => out += "&gt;",
            '"' => out += "&quot;",
            '\'' => out += "&#39;",
            _ => out.push(c),
        }
    }
    out
}
fn in_link(text: &str) -> String {
    let same = |b: u8| b.is_ascii_alphanumeric() || b"_,+-.".contains(&b);
    text.bytes().map(|b| if same(b) { (b as char).to_string() } else { format!("%{b:02X}") }).collect()
}
pub fn time(steps: u32) -> String {
    let hundredths = steps % (60 * STEPS) * 100 / STEPS;
    format!("{}:{:02}.{:02}", steps / (60 * STEPS), hundredths / 100, hundredths % 100)
}
/// The day of seconds since 1970, in UTC (Howard Hinnant's civil_from_days).
pub fn day(seconds: i64) -> String {
    let days = seconds.div_euclid(86400) + 719_468;
    let (era, of_era) = (days.div_euclid(146_097), days.rem_euclid(146_097));
    let year = (of_era - of_era / 1460 + of_era / 36524 - of_era / 146_096) / 365;
    let of_year = of_era - (365 * year + year / 4 - year / 100);
    let from_march = (5 * of_year + 2) / 153;
    let month = if from_march < 10 { from_march + 3 } else { from_march - 9 };
    format!("{}-{month:02}-{:02}", year + era * 400 + i64::from(month <= 2), of_year - (153 * from_march + 2) / 5 + 1)
}
fn to_beat(level: u8, stage: u8, rules: &str) -> Option<u32> {
    // It was played as the game came, and is no time to beat for anything else.
    let numbers = |line: &str| line.split(' ').map(|n| n.parse().ok()).collect::<Option<Vec<u32>>>();
    let mut all = RECORDS.lines().filter_map(numbers).filter(|n| n.len() == 3);
    all.find(|n| rules == "klassic" && n[0] == level.into() && n[1] == stage.into()).map(|n| n[2])
}
fn level_name(level: u8) -> &'static str {
    LEVELS.iter().find(|l| l.0 == level).map_or("?", |l| l.1)
}
fn stage_link(level: u8, stage: u8, rules: &str) -> String {
    format!("<a href=\"/stage/{level}/{stage}/{}\">{} {stage}</a>", in_link(rules), level_name(level))
}
fn player_link(name: &str) -> String {
    format!("<a href=\"/player/{}\">{}</a>", in_link(name), plain(name))
}
fn rules_words(rules: &str) -> String {
    plain(&rules.replace(',', ", ").replace(['-', '_'], " "))
}

fn page(title: &str, body: &str) -> String {
    format!(
        "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>{title} - Evil Engine</title>\
         <meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><meta http-equiv=\"refresh\" content=\"30\">\
         <link rel=\"stylesheet\" href=\"/style.css\"></head>\n<body><header><a href=\"/\">Evil Engine</a></header>\n<main><h1>{title}</h1>\n{body}</main>\n\
         <footer>Every run with a place was played again by the game itself, to the same end. This page renews itself.</footer></body></html>\n"
    )
}
/// `rows`: whole `<tr>`s.
fn table(heads: &[&str], rows: &str) -> String {
    let heads: String = heads.iter().map(|h| format!("<th>{h}</th>")).collect();
    format!("<div class=\"wide\"><table><thead><tr>{heads}</tr></thead><tbody>\n{rows}</tbody></table></div>\n")
}
fn tabs(all: &[String], now: &str, link: impl Fn(&str) -> String) -> String {
    let one = |r: &String| {
        let here = if r == now { " aria-current=\"page\"" } else { "" };
        format!("<a href=\"{}\"{here}>{}</a>", link(&in_link(r)), rules_words(r))
    };
    format!("<nav aria-label=\"Rules\">{}</nav>\n", all.iter().map(one).collect::<String>())
}

pub fn home(rules: &str, all: &[String], ranked: &[Ranked], best: &[Best], newest: &[Best]) -> String {
    let mut body = tabs(all, rules, |r| format!("/rules/{r}"));
    body += "<section><h2>Players</h2>\n";
    if ranked.is_empty() {
        body += "<p>Nobody has a place under these rules yet.</p>\n";
    } else {
        let mut rows = String::new();
        for (place, row) in crate::web::places(ranked) {
            let _ = writeln!(rows, "<tr><td>{place}</td><td>{}</td><td>{}</td><td>{}</td></tr>", player_link(&row.name), row.points, row.stages);
        }
        body += &table(&["Place", "Player", "Points", "Stages"], &rows);
        body += "<p class=\"note\">The quickest run of a stage is 100 points, one that took twice as long 50.</p>\n";
    }
    body += "</section>\n";
    if !newest.is_empty() {
        body += "<section><h2>Newest</h2>\n";
        let mut rows = String::new();
        for n in newest {
            let (stage, who) = (stage_link(n.level, n.stage, rules), player_link(&n.name));
            let _ = writeln!(rows, "<tr><td>{stage}</td><td>{}</td><td>{who}</td><td>{}</td></tr>", time(n.steps), day(n.sent));
        }
        body += &table(&["Stage", "Time", "Player", "Sent"], &rows);
        body += "</section>\n";
    }
    body += "<section class=\"all\"><h2>Stages</h2>\n";
    let mut rows = String::new();
    for (level, _) in LEVELS {
        for stage in 1..=20 {
            let (first, record) = (best.iter().find(|b| (b.level, b.stage) == (level, stage)), to_beat(level, stage, rules));
            if first.is_none() && record.is_none() {
                continue;
            }
            let (quick, who) = first.map_or((String::new(), String::new()), |b| (time(b.steps), player_link(&b.name)));
            let runs = first.map_or(0, |b| b.runs);
            let speedrun = record.map_or(String::new(), time);
            let _ = writeln!(
                rows,
                "<tr><td>{}</td><td>{quick}</td><td>{who}</td><td>{speedrun}</td><td>{runs}</td></tr>",
                stage_link(level, stage, rules)
            );
        }
    }
    if rows.is_empty() {
        body += "<p>No stage has a run yet.</p>\n";
    } else {
        body += &table(&["Stage", "Best", "Player", "Speedrun", "Runs"], &rows);
    }
    page("Leaderboard", &(body + "</section>\n"))
}

pub fn stage(level: u8, stage: u8, rules: &str, all: &[String], rows: &[Row]) -> String {
    let mut body = tabs(all, rules, |r| format!("/stage/{level}/{stage}/{r}"));
    if let Some(steps) = to_beat(level, stage, rules) {
        let _ = writeln!(body, "<p>Time to beat, from a speedrun of the whole game: <b>{}</b></p>", time(steps));
    }
    if rows.is_empty() {
        body += "<p>Nobody has sent a run of this stage yet.</p>\n";
    } else {
        let mut out = String::new();
        for (at, row) in rows.iter().enumerate() {
            let place = if row.checked == Checked::True as i64 { (at + 1).to_string() } else { waits(row.checked).into() };
            let (who, id) = (player_link(&row.name), &row.id);
            let run = format!("<a href=\"/v1/runs/{id}\" download=\"{level}-{stage}-{}.replay\">run</a>", plain(rules));
            let _ = writeln!(out, "<tr><td>{place}</td><td>{who}</td><td>{}</td><td>{}</td><td>{run}</td></tr>", time(row.steps), day(row.sent));
        }
        body += &table(&["Place", "Player", "Time", "Sent", "Replay"], &out);
    }
    page(&format!("{} {stage}", level_name(level)), &body)
}
fn waits(checked: i64) -> &'static str {
    if checked_name(checked) == "other" { "other version" } else { "not checked yet" }
}

pub fn player(name: &str, runs: &[Mine]) -> String {
    let mut body = String::new();
    if runs.is_empty() {
        body += "<p>No runs.</p>\n";
    }
    for rules in runs.iter().map(|r| &r.rules).collect::<std::collections::BTreeSet<_>>() {
        let mut rows = String::new();
        for (level, _) in LEVELS {
            for r in runs.iter().filter(|r| r.level == level && r.rules == *rules) {
                let place = r.place.map_or_else(|| waits(r.checked).to_string(), |p| p.to_string());
                let link = stage_link(r.level, r.stage, rules);
                let _ = writeln!(rows, "<tr><td>{link}</td><td>{place}</td><td>{}</td><td>{}</td></tr>", time(r.steps), day(r.sent));
            }
        }
        let _ = writeln!(body, "<section><h2><a href=\"/rules/{}\">{}</a></h2>", in_link(rules), rules_words(rules));
        body += &table(&["Stage", "Place", "Time", "Sent"], &rows);
        body += "</section>\n";
    }
    body += "<p class=\"note\">Is this you, and you want it gone? Ask whoever runs this server: they can take away the name and all its runs.</p>\n";
    page(&plain(name), &body)
}

pub fn nothing() -> String {
    page("There is nothing here", "<p><a href=\"/\">To the leaderboard</a></p>\n")
}
