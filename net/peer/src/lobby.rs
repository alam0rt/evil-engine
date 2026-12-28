//! The lobby: who is in it, what is said, and who watches whom.
//!
//! One player hosts it, and all others are connected to them. Who watches somebody is connected to that player. One
//! task has all of the state, and everything that happens comes to it as an `Event`.
use crate::gift::{self, Gift, Kind, Offer};
use crate::link::{Lines, Out};
use crate::show::{self, Show};
use crate::words::{self, MOST_NAME, MOST_TEXT, MOST_TITLE};
use iroh::Watcher;
use iroh::endpoint::{Connection, SendStream};
use iroh::{Endpoint, EndpointAddr, EndpointId};
use iroh_mdns_address_lookup::{DiscoveryEvent, MdnsAddressLookup};
use iroh_tickets::endpoint::EndpointTicket;
use n0_future::StreamExt;
use std::collections::{BTreeMap, BTreeSet};
use std::sync::Arc;
use std::time::{Duration, Instant};
use tokio::sync::{Semaphore, mpsc};
use tokio::task::AbortHandle;
use tokio::time::timeout;

pub const ALPN: &[u8] = b"evil-engine/1";
pub const MOST_MEMBERS: usize = 16;
const MOST_FOUND: usize = 32;
const MOST_WATCHERS: usize = 8;
const MOST_GUESTS: usize = 40; // connections at once
const PATIENCE: Duration = Duration::from_secs(8);
const MOST_SENT: usize = 4; // files at once
const FILE_PATIENCE: Duration = Duration::from_secs(120);

#[derive(Clone)]
struct Member {
    name: String,
    version: String,
    allows: bool,
    place: (u8, u8),
    at: EndpointAddr,
}
impl Member {
    /// As it goes over the line, after the number: the name is last, it may have spaces.
    fn text(&self) -> String {
        let ticket = EndpointTicket::new(self.at.clone());
        format!("{} {} {} {} {ticket} {}", u8::from(self.allows), self.place.0, self.place.1, self.version, self.name)
    }
    fn read(text: &str) -> Option<Self> {
        let [allows, level, stage, version, ticket, name] = text.splitn(6, ' ').collect::<Vec<_>>().try_into().ok()?;
        (words::is_version(version) && words::is_clean(name, MOST_NAME)).then_some(())?;
        let ticket: EndpointTicket = ticket.parse().ok()?;
        Some(Member {
            name: name.into(),
            version: version.into(),
            allows: words::yes(allows)?,
            place: words::place(level, stage)?,
            at: ticket.endpoint_addr().clone(),
        })
    }
    /// For the game, which has no use for addresses.
    fn told(&self) -> String {
        format!("{} {} {} {} {}", u8::from(self.allows), self.place.0, self.place.1, self.version, self.name)
    }
}

struct Guest {
    link: Connection,
    out: Out,
    spoke: (Instant, u32),
}
enum Place {
    Alone,
    Joining(AbortHandle),
    Host { title: String, guests: BTreeMap<u32, Guest>, next: u32 },
    Guest { out: Out, link: Connection, me: Option<u32> },
}

enum Event {
    Found(DiscoveryEvent),
    Address(EndpointAddr),
    Hello(Connection, Out, Member, Lines),
    WantsToWatch(Connection, Out),
    WantsFile(Connection, SendStream, u32),
    Fetched(u64, Result<(), String>),
    Joined(u64, Result<(Connection, Out, Lines), String>),
    FromGuest(u32, String),
    GuestLeft(u32),
    WatcherLeft,
    FromHost(u64, String),
    HostLeft(u64),
    Watched(u64, String),
}

pub struct Lobby {
    net: Endpoint,
    me: Member,
    place: Place,
    members: BTreeMap<u32, Member>, // 0 = the host
    found: BTreeSet<EndpointId>,    // lobbies in this network, that the game knows of
    offers: BTreeMap<u32, Offer>,
    gift: Option<Gift>, // our own
    gifts: u32,
    sending: Arc<Semaphore>,
    fetching: Option<AbortHandle>,
    show: Show,
    watchers: Vec<(Connection, AbortHandle)>,
    watched: usize, // so many, as the game was told
    watching: Option<AbortHandle>,
    muted: BTreeSet<EndpointId>, // by key: they stay so with another name, and in the next lobby
    times: u64,                  // so that what comes late from an earlier lobby is not taken for this one's
    events: mpsc::Sender<Event>,
    out: mpsc::Sender<String>,
}

/// Until the game closes its end. `commands` and `out`: README.md.
pub async fn run(net: Endpoint, lan: Option<MdnsAddressLookup>, online: bool, mut commands: mpsc::Receiver<String>, out: mpsc::Sender<String>) {
    let (events, mut happened) = mpsc::channel(256);
    let me = Member { name: "Klaymen".into(), version: "unknown".into(), allows: false, place: (0, 0), at: net.addr() };
    if let Some(lan) = lan {
        let events = events.clone();
        tokio::spawn(async move {
            let mut found = lan.subscribe().await;
            while let Some(event) = found.next().await {
                if events.send(Event::Found(event)).await.is_err() {
                    break;
                }
            }
        });
    }
    let addresses = events.clone();
    let mut address = net.watch_addr().stream();
    let relay = net.clone();
    tokio::spawn(async move {
        while let Some(at) = address.next().await {
            if addresses.send(Event::Address(at)).await.is_err() {
                break;
            }
        }
    });
    if online {
        let out = out.clone();
        tokio::spawn(async move {
            let answers = timeout(PATIENCE, relay.online()).await.is_ok();
            let _ = out.send(if answers { "online".into() } else { "no the relay does not answer".into() }).await;
        });
    }
    let answers = tokio::spawn(answer(net.clone(), events.clone()));
    let mut lobby = Lobby {
        net,
        me,
        place: Place::Alone,
        members: BTreeMap::new(),
        found: BTreeSet::new(),
        offers: BTreeMap::new(),
        gift: None,
        gifts: 0,
        sending: Arc::new(Semaphore::new(MOST_SENT)),
        fetching: None,
        show: Show::new(),
        watchers: Vec::new(),
        watched: 0,
        watching: None,
        muted: BTreeSet::new(),
        times: 0,
        events,
        out,
    };
    lobby.tell(format!("ready {}", lobby.net.id())).await;
    loop {
        tokio::select! {
            line = commands.recv() => match line {
                Some(line) => lobby.command(&line).await,
                None => break,
            },
            Some(event) = happened.recv() => lobby.event(event).await,
        }
        lobby.count_watchers().await;
    }
    answers.abort();
    lobby.leave();
    // Those who are told that we leave are to hear it.
    tokio::time::sleep(Duration::from_millis(100)).await;
    let _ = timeout(Duration::from_secs(2), lobby.net.close()).await;
}

/// Everybody who calls. None of them can hold up another, or stay without saying what they want.
async fn answer(net: Endpoint, events: mpsc::Sender<Event>) {
    let room = Arc::new(Semaphore::new(MOST_GUESTS));
    while let Some(call) = net.accept().await {
        let Ok(seat) = room.clone().try_acquire_owned() else {
            call.refuse();
            continue;
        };
        let events = events.clone();
        tokio::spawn(async move {
            let first = async {
                let link = call.await.ok()?;
                let (to, from) = link.accept_bi().await.ok()?;
                let mut lines = Lines::new(from);
                let line = lines.next().await?;
                Some((link, to, lines, line))
            };
            let Ok(Some((link, to, lines, line))) = timeout(PATIENCE, first).await else { return };
            if let Some(id) = line.strip_prefix("fetch ").and_then(|id| id.parse().ok()) {
                if events.send(Event::WantsFile(link.clone(), to, id)).await.is_ok() {
                    link.closed().await;
                }
                return drop(seat);
            }
            let out = Out::new(to, link.clone());
            let event = match line.split_once(' ') {
                Some(("hello", text)) => match Member::read(text) {
                    // Nobody can come as somebody else: the connection proves who it is.
                    Some(member) if member.at.id == link.remote_id() => Event::Hello(link.clone(), out, member, lines),
                    _ => return refuse(&out, "they have another version"),
                },
                None if line == "watch" => Event::WantsToWatch(link.clone(), out),
                _ => return refuse(&out, "they have another version"),
            };
            if events.send(event).await.is_ok() {
                link.closed().await;
            }
            drop(seat);
        });
    }
}

fn refuse(out: &Out, why: &str) {
    out.say(format!("no {why}"));
}

impl Lobby {
    async fn tell(&self, line: String) {
        let _ = self.out.send(line).await;
    }

    // ---- from the game ----

    async fn command(&mut self, line: &str) {
        let (what, rest) = line.split_once(' ').unwrap_or((line, ""));
        match what {
            "name" => {
                let name = words::clean(rest, MOST_NAME);
                if !name.is_empty() && name != self.me.name {
                    self.me.name = name;
                    self.i_changed().await;
                }
            }
            "version" if words::is_version(rest) => self.me.version = rest.into(),
            "allow" => {
                if let Some(allows) = words::yes(rest).filter(|a| *a != self.me.allows) {
                    self.me.allows = allows;
                    if !allows {
                        self.send_watchers_away();
                    }
                    self.i_changed().await;
                }
            }
            "host" => self.host(words::clean(rest, MOST_TITLE)).await,
            "join" => self.join(rest).await,
            "leave" => {
                self.leave();
                self.tell("alone".into()).await;
            }
            "say" => self.say(words::clean(rest, MOST_TEXT)).await,
            "begin" => self.show.begin(),
            "end" => {
                self.show.end();
                self.i_am_at((0, 0)).await;
            }
            "run" => {
                if !self.show.line(rest) {
                    self.tell(format!("no the others would not understand: {rest:.60}")).await;
                } else if let Some((level, stage)) = rest.strip_prefix("stage ").and_then(|p| p.split_once(' '))
                    && let Some(place) = words::place(level, stage)
                {
                    self.i_am_at(place).await;
                }
            }
            "watch" => self.watch(rest).await,
            "unwatch" => self.unwatch(),
            "mute" => self.mute(rest).await,
            "offer" => self.offer(rest).await,
            "fetch" => self.fetch(rest).await,
            _ => self.tell(format!("no there is no command {what:.20}")).await,
        }
    }

    async fn host(&mut self, title: String) {
        self.leave();
        let title = if title.is_empty() { words::clean(&format!("{}'s lobby", self.me.name), MOST_TITLE) } else { title };
        self.place = Place::Host { title: title.clone(), guests: BTreeMap::new(), next: 1 };
        self.me.at = self.net.addr();
        self.members.insert(0, self.me.clone());
        self.announce();
        self.tell(format!("lobby 0 {title}")).await;
        self.tell(format!("member 0 {}", self.me.told())).await;
        self.invite().await;
    }
    async fn invite(&self) {
        if let Place::Host { .. } = self.place {
            self.tell(format!("invite {}", EndpointTicket::new(self.me.at.clone()))).await;
        }
    }

    /// `to`: the number of a lobby that was found in this network, or an invitation.
    async fn join(&mut self, to: &str) {
        let at = match to.parse::<EndpointId>() {
            Ok(id) => EndpointAddr::new(id),
            Err(_) => match to.trim().parse::<EndpointTicket>() {
                Ok(ticket) => ticket.endpoint_addr().clone(),
                Err(_) => return self.tell("no that is not an invitation".into()).await,
            },
        };
        self.leave();
        self.me.at = self.net.addr();
        let (net, hello, events, times) = (self.net.clone(), format!("hello {}", self.me.text()), self.events.clone(), self.times);
        let task = tokio::spawn(async move {
            let joined = match timeout(PATIENCE, open(&net, at, hello)).await {
                Ok(Some(all)) => Ok(all),
                _ => Err("nobody answers there".to_string()),
            };
            let _ = events.send(Event::Joined(times, joined)).await;
        });
        self.place = Place::Joining(task.abort_handle());
    }

    fn leave(&mut self) {
        self.times += 1;
        self.unwatch();
        self.send_watchers_away();
        self.gift = None;
        self.offers.clear();
        if let Some(task) = self.fetching.take() {
            task.abort();
        }
        self.members.clear();
        // What was still to be said is, then the connections end by themselves: see `Out`.
        if let Place::Joining(task) = std::mem::replace(&mut self.place, Place::Alone) {
            task.abort();
        }
        self.announce();
    }

    async fn say(&mut self, text: String) {
        if text.is_empty() {
            return;
        }
        match &self.place {
            Place::Host { .. } => self.said(0, &text).await,
            Place::Guest { out, .. } => {
                out.say(format!("say {text}"));
            }
            _ => self.tell("no you are in no lobby".into()).await,
        }
    }

    async fn count_watchers(&mut self) {
        self.watchers.retain(|(link, _)| link.close_reason().is_none());
        if self.watchers.len() != self.watched {
            self.watched = self.watchers.len();
            self.tell(format!("watched {}", self.watched)).await;
        }
    }

    /// `N 1`: nothing that they say or offer gets to the game any more. Nobody else hears of it, nor do they.
    async fn mute(&mut self, what: &str) {
        let Some((number, on)) = what.split_once(' ').and_then(|(n, on)| Some((n.parse::<u32>().ok()?, words::yes(on)?))) else { return };
        let Some(id) = self.members.get(&number).map(|m| m.at.id).filter(|id| *id != self.net.id()) else { return };
        if on {
            self.muted.insert(id);
        } else {
            self.muted.remove(&id);
        }
        self.tell(format!("muted {number} {}", u8::from(on))).await;
        if let Some(offer) = self.offers.get(&number).cloned() {
            self.tell_offer(number, Some(&offer)).await;
        }
    }
    fn is_muted(&self, number: u32) -> bool {
        self.members.get(&number).is_some_and(|m| self.muted.contains(&m.at.id))
    }
    async fn tell_offer(&self, number: u32, offer: Option<&Offer>) {
        let offer = offer.filter(|_| !self.is_muted(number));
        self.tell(format!("offer {number} {}", offer.map_or("-".into(), Offer::told))).await;
    }
    async fn tell_member(&self, number: u32) {
        let Some(member) = self.members.get(&number) else { return };
        self.tell(format!("member {number} {}", member.told())).await;
        if self.is_muted(number) {
            self.tell(format!("muted {number} 1")).await;
        }
    }

    /// `KIND PATH<tab>TITLE`, or nothing: not any more.
    async fn offer(&mut self, what: &str) {
        let me = match &self.place {
            Place::Host { .. } => 0,
            Place::Guest { me: Some(me), .. } => *me,
            _ => return self.tell("no you are in no lobby".into()).await,
        };
        self.gift = None;
        if let Some((kind, rest)) = what.split_once(' ')
            && let (Some(kind), Some((path, title))) = (Kind::read(kind), rest.split_once('\t'))
        {
            self.gifts += 1;
            match Gift::open(self.gifts, kind, title, path) {
                Ok(gift) => self.gift = Some(gift),
                Err(why) => self.tell(format!("no {}", words::clean(&why, MOST_TEXT))).await,
            }
        }
        let offer = self.gift.as_ref().map(|g| g.offer.clone());
        if let Place::Guest { out, .. } = &self.place {
            out.say(format!("offer {}", offer.map_or("0".into(), |o| o.text())));
        } else {
            self.offered(me, offer).await;
        }
    }
    /// The host tells all, also the one who offers it.
    async fn offered(&mut self, number: u32, offer: Option<Offer>) {
        if offer.is_none() && !self.offers.contains_key(&number) {
            return;
        }
        self.tell_guests(&format!("offer {number} {}", offer.as_ref().map_or("0".into(), Offer::text)));
        self.keep_offer(number, offer).await;
    }
    async fn keep_offer(&mut self, number: u32, offer: Option<Offer>) {
        self.tell_offer(number, offer.as_ref()).await;
        match offer {
            Some(offer) => self.offers.insert(number, offer),
            None => self.offers.remove(&number),
        };
    }
    /// `N PATH`: what that member offers, into that file.
    async fn fetch(&mut self, what: &str) {
        let (whom, path) = what.split_once(' ').unwrap_or((what, ""));
        let whom: u32 = whom.parse().unwrap_or(u32::MAX);
        let (Some(member), Some(offer)) = (self.members.get(&whom), self.offers.get(&whom)) else {
            return self.tell("no it is not offered any more".into()).await;
        };
        if member.at.id == self.net.id() || path.is_empty() {
            return self.tell("no that is your own".into()).await;
        }
        if self.fetching.as_ref().is_some_and(|t| !t.is_finished()) {
            return self.tell("no one after the other".into()).await;
        }
        let (net, at, offer, path) = (self.net.clone(), member.at.clone(), offer.clone(), path.to_string());
        let (events, times) = (self.events.clone(), self.times);
        let task = tokio::spawn(async move {
            let all = async {
                let ask = open(&net, at, format!("fetch {}", offer.id));
                let Ok(Some((link, _out, lines))) = timeout(PATIENCE, ask).await else { return Err("nobody answers there".to_string()) };
                let got = gift::receive(lines, &offer, &path).await;
                link.close(0u32.into(), b"");
                got
            };
            let got = timeout(FILE_PATIENCE, all).await.unwrap_or_else(|_| Err("it takes too long".into()));
            let _ = events.send(Event::Fetched(times, got)).await;
        });
        self.fetching = Some(task.abort_handle());
    }

    async fn i_am_at(&mut self, place: (u8, u8)) {
        if self.me.place != place {
            self.me.place = place;
            self.i_changed().await;
        }
    }
    async fn i_changed(&mut self) {
        match &self.place {
            Place::Host { .. } => {
                self.members.insert(0, self.me.clone());
                self.changed(0).await;
            }
            Place::Guest { out, .. } => {
                out.say(format!("me {}", self.me.text()));
            }
            _ => {}
        }
    }

    async fn watch(&mut self, whom: &str) {
        self.unwatch();
        let member = whom.parse().ok().and_then(|n: u32| self.members.get(&n)).filter(|m| m.at.id != self.net.id());
        let Some(member) = member else { return self.tell("no there is nobody".into()).await };
        if !member.allows {
            return self.tell("no they do not want to be watched".into()).await;
        }
        let (net, at, events, times) = (self.net.clone(), member.at.clone(), self.events.clone(), self.times);
        let task = tokio::spawn(async move {
            let say = |line: String| events.send(Event::Watched(times, line));
            let Ok(Some((link, _out, mut lines))) = timeout(PATIENCE, open(&net, at, "watch".into())).await else {
                let _ = say("no nobody answers there".into()).await;
                return;
            };
            let mut reader = None;
            while let Some(line) = lines.next().await {
                let good = match line.as_str() {
                    "begin" => {
                        reader = Some(evil_run::Reader::default());
                        true
                    }
                    "end" => reader.take().is_some(),
                    _ if line.starts_with("no ") => {
                        let why = words::clean(&line[3..], MOST_TEXT);
                        let _ = say(format!("no {why}")).await;
                        break;
                    }
                    // The game's own reader is not made for strangers. This one is.
                    _ => reader.as_mut().is_some_and(|r| show::takes(r, &line)),
                };
                if !good {
                    let _ = say("no that is not understood".into()).await;
                    break;
                }
                let line = if line == "begin" || line == "end" { line } else { format!("run {line}") };
                if say(line).await.is_err() {
                    break;
                }
            }
            link.close(0u32.into(), b"");
            let _ = say("unwatched".into()).await;
        });
        self.watching = Some(task.abort_handle());
    }
    fn unwatch(&mut self) {
        if let Some(task) = self.watching.take() {
            task.abort();
        }
    }
    fn send_watchers_away(&mut self) {
        for (link, task) in self.watchers.drain(..) {
            task.abort();
            link.close(0u32.into(), b"");
        }
    }

    // ---- from the others ----

    async fn event(&mut self, event: Event) {
        match event {
            Event::Found(event) => self.found(event).await,
            // Another network, or the relay is there now.
            Event::Address(at) if at != self.me.at => {
                self.me.at = at;
                self.i_changed().await;
                self.invite().await;
            }
            Event::Hello(link, out, member, lines) => self.hello(link, out, member, lines).await,
            Event::WantsToWatch(link, out) => self.wants_to_watch(link, out),
            Event::WantsFile(link, to, id) => self.wants_file(link, to, id),
            Event::Fetched(times, got) if times == self.times => {
                self.fetching = None;
                self.tell(got.map_or_else(|why| format!("no {why}"), |()| "fetched".into())).await;
            }
            Event::Joined(times, joined) if times == self.times => match joined {
                Err(why) => {
                    self.place = Place::Alone;
                    self.tell(format!("no {why}")).await;
                    self.tell("alone".into()).await;
                }
                Ok((link, out, mut lines)) => {
                    let events = self.events.clone();
                    self.place = Place::Guest { out, link, me: None };
                    tokio::spawn(async move {
                        while let Some(line) = lines.next().await {
                            if events.send(Event::FromHost(times, line)).await.is_err() {
                                return;
                            }
                        }
                        let _ = events.send(Event::HostLeft(times)).await;
                    });
                }
            },
            Event::FromHost(times, line) if times == self.times => {
                let understood = self.host_says(&line).await.is_some();
                if !understood {
                    self.leave();
                    self.tell("no the host's program is another one".into()).await;
                    self.tell("alone".into()).await;
                }
            }
            Event::HostLeft(times) if times == self.times => {
                if let Place::Guest { link, .. } = &self.place {
                    let id = link.remote_id();
                    if self.found.remove(&id) {
                        self.tell(format!("gone {id}")).await;
                    }
                }
                self.leave();
                self.tell("alone".into()).await;
            }
            Event::Watched(times, line) if times == self.times => self.tell(line).await,
            Event::FromGuest(number, line) => {
                let understood = self.guest_says(number, &line).await.is_some();
                if !understood {
                    self.guest_leaves(number).await;
                }
            }
            Event::GuestLeft(number) => self.guest_leaves(number).await,
            Event::WatcherLeft => {} // they are counted after everything that happens
            _ => {}
        }
    }

    /// In this network: what a host says about the lobby, before anybody is connected.
    async fn found(&mut self, event: DiscoveryEvent) {
        let (id, text) = match event {
            DiscoveryEvent::Discovered { endpoint_info, .. } => {
                (endpoint_info.endpoint_id, endpoint_info.data.user_data().map(ToString::to_string).unwrap_or_default())
            }
            DiscoveryEvent::Expired { endpoint_id } => (endpoint_id, String::new()),
            _ => return,
        };
        let lobby = text.strip_prefix("1 ").and_then(|t| t.split_once(' '));
        let lobby = lobby.and_then(|(n, title)| Some((n.parse::<usize>().ok()?, title)));
        match lobby {
            Some((n, title)) if (1..=MOST_MEMBERS).contains(&n) && words::is_clean(title, MOST_TITLE) => {
                if self.found.contains(&id) || self.found.len() < MOST_FOUND {
                    self.found.insert(id);
                    self.tell(format!("found {id} {n} {title}")).await;
                }
            }
            _ => {
                if self.found.remove(&id) {
                    self.tell(format!("gone {id}")).await;
                }
            }
        }
    }
    fn announce(&self) {
        let text = match &self.place {
            Place::Host { title, .. } => format!("1 {} {title}", self.members.len()),
            _ => "0".into(), // nothing at all would leave the old text there
        };
        self.net.set_user_data_for_address_lookup(text.parse().ok());
    }

    async fn hello(&mut self, link: Connection, out: Out, member: Member, mut lines: Lines) {
        let Place::Host { title, guests, next } = &mut self.place else {
            return refuse(&out, "there is no lobby here");
        };
        if guests.len() + 1 >= MOST_MEMBERS {
            return refuse(&out, "the lobby is full");
        }
        if self.members.values().any(|m| m.at.id == member.at.id) {
            return refuse(&out, "you are there already");
        }
        let number = *next;
        *next += 1;
        out.say(format!("lobby {number} {title}"));
        for (n, m) in &self.members {
            out.say(format!("member {n} {}", m.text()));
        }
        for (n, o) in &self.offers {
            out.say(format!("offer {n} {}", o.text()));
        }
        guests.insert(number, Guest { link, out, spoke: (Instant::now(), 0) });
        self.members.insert(number, member);
        let events = self.events.clone();
        tokio::spawn(async move {
            while let Some(line) = lines.next().await {
                if events.send(Event::FromGuest(number, line)).await.is_err() {
                    return;
                }
            }
            let _ = events.send(Event::GuestLeft(number)).await;
        });
        self.changed(number).await;
        self.announce();
    }

    async fn guest_says(&mut self, number: u32, line: &str) -> Option<()> {
        let Place::Host { guests, .. } = &mut self.place else { return Some(()) };
        let Some(guest) = guests.get_mut(&number) else { return Some(()) };
        // Ten lines in five seconds are enough for anybody.
        if guest.spoke.0.elapsed() > Duration::from_secs(5) {
            guest.spoke = (Instant::now(), 0);
        }
        guest.spoke.1 += 1;
        if guest.spoke.1 > 10 {
            guest.out.say("no you say too much".into());
            return None;
        }
        match line.split_once(' ')? {
            ("say", text) if words::is_clean(text, MOST_TEXT) => self.said(number, text).await,
            ("offer", text) => {
                let offer = Offer::read(text)?;
                self.offered(number, offer).await;
            }
            ("me", text) => {
                let member = Member::read(text)?;
                (member.at.id == self.members.get(&number)?.at.id).then_some(())?;
                self.members.insert(number, member);
                self.changed(number).await;
            }
            _ => return None,
        }
        Some(())
    }
    async fn guest_leaves(&mut self, number: u32) {
        let Place::Host { guests, .. } = &mut self.place else { return };
        if guests.remove(&number).is_none() {
            return;
        }
        if let Some(member) = self.members.remove(&number) {
            self.send_watcher_away(member.at.id);
        }
        self.offers.remove(&number);
        self.tell_guests(&format!("left {number}"));
        self.tell(format!("left {number}")).await;
        self.announce();
    }
    fn send_watcher_away(&mut self, id: EndpointId) {
        self.watchers.retain(|(link, task)| {
            if link.remote_id() == id {
                task.abort();
                link.close(0u32.into(), b"");
            }
            link.remote_id() != id
        });
    }

    fn tell_guests(&mut self, line: &str) {
        if let Place::Host { guests, .. } = &mut self.place {
            for guest in guests.values() {
                if !guest.out.say(line.into()) {
                    guest.link.close(0u32.into(), b"too slow"); // GuestLeft comes from that
                }
            }
        }
    }
    async fn said(&mut self, number: u32, text: &str) {
        self.tell_guests(&format!("chat {number} {text}"));
        if !self.is_muted(number) {
            self.tell(format!("chat {number} {text}")).await;
        }
    }
    async fn changed(&mut self, number: u32) {
        let Some(member) = self.members.get(&number).cloned() else { return };
        self.tell_guests(&format!("member {number} {}", member.text()));
        self.tell_member(number).await;
    }

    async fn host_says(&mut self, line: &str) -> Option<()> {
        let Place::Guest { me, link, .. } = &mut self.place else { return Some(()) };
        let host = link.remote_id();
        let (what, rest) = line.split_once(' ')?;
        if what == "no" {
            let why = words::clean(rest, MOST_TEXT);
            self.tell(format!("no {why}")).await;
            return Some(()); // and hangs up
        }
        let (number, rest) = rest.split_once(' ').unwrap_or((rest, ""));
        let number: u32 = number.parse().ok()?;
        match what {
            "lobby" if me.is_none() && words::is_clean(rest, MOST_TITLE) => *me = Some(number),
            "member" => {
                let member = Member::read(rest)?;
                (number != 0 || member.at.id == host).then_some(())?;
                (self.members.contains_key(&number) || self.members.len() < MOST_MEMBERS).then_some(())?;
                self.members.insert(number, member);
                self.tell_member(number).await;
                return Some(());
            }
            "offer" if self.members.contains_key(&number) => {
                self.keep_offer(number, Offer::read(rest)?).await;
                return Some(());
            }
            "left" => {
                self.offers.remove(&number);
                if let Some(member) = self.members.remove(&number) {
                    self.send_watcher_away(member.at.id);
                }
            }
            "chat" if self.members.contains_key(&number) && words::is_clean(rest, MOST_TEXT) => {
                if self.is_muted(number) {
                    return Some(());
                }
            }
            _ => return None,
        }
        self.tell(line.into()).await;
        Some(())
    }

    /// What is offered goes to the members of the lobby, and to nobody else.
    fn wants_file(&mut self, link: Connection, to: SendStream, id: u32) {
        let member = self.members.values().any(|m| m.at.id == link.remote_id());
        let bytes = self.gift.as_ref().filter(|g| member && g.offer.id == id).map(|g| g.bytes.clone());
        let (why, seat) = match (&bytes, self.sending.clone().try_acquire_owned()) {
            (None, _) => ("it is not offered any more", None),
            (_, Err(_)) => ("too many ask for it, try again", None),
            (_, Ok(seat)) => ("", Some(seat)),
        };
        let (Some(bytes), Some(seat)) = (bytes, seat) else { return refuse(&Out::new(to, link), why) };
        tokio::spawn(async move {
            let _ = timeout(FILE_PATIENCE, gift::send(to, bytes)).await;
            link.close(0u32.into(), b"");
            drop(seat);
        });
    }

    /// Only who is in the same lobby, and only while the player allows it.
    fn wants_to_watch(&mut self, link: Connection, out: Out) {
        self.watchers.retain(|(link, _)| link.close_reason().is_none());
        let id = link.remote_id();
        let why = if !self.members.values().any(|m| m.at.id == id) {
            "you are not in their lobby"
        } else if !self.me.allows {
            "they do not want to be watched"
        } else if self.watchers.len() >= MOST_WATCHERS {
            "too many watch already"
        } else {
            self.send_watcher_away(id); // the same one once more
            let mut seat = self.show.seat();
            let ends = link.clone();
            let events = self.events.clone();
            let task = tokio::spawn(async move {
                let all = async {
                    while let Some(lines) = seat.next().await {
                        for line in lines {
                            if !out.wait_say(line.to_string()).await {
                                return;
                            }
                        }
                    }
                };
                tokio::select! { () = all => {}, _ = ends.closed() => {} }
                drop(out); // that ends the connection, when the last words are there
                ends.closed().await;
                let _ = events.send(Event::WatcherLeft).await;
            });
            self.watchers.push((link, task.abort_handle()));
            return;
        };
        refuse(&out, why);
    }
}

async fn open(net: &Endpoint, at: EndpointAddr, first: String) -> Option<(Connection, Out, Lines)> {
    let link = net.connect(at, ALPN).await.ok()?;
    let (to, from) = link.open_bi().await.ok()?;
    let out = Out::new(to, link.clone());
    out.say(first);
    Some((link, out, Lines::new(from)))
}
