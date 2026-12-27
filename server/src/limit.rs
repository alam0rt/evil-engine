//! How often one address may ask. Only in memory, and forgotten after an hour: no address is ever written down.
use std::collections::HashMap;
use std::net::IpAddr;
use std::time::Instant;

const MOST_ADDRESSES: usize = 100_000;
const FORGET: f64 = 3600.0;
/// So many at once, and then one more every so many seconds.
const WRITES: (f64, f64) = (30.0, 30.0);
const READS: (f64, f64) = (120.0, 0.5);

#[derive(Default)]
pub struct Limits {
    known: HashMap<IpAddr, [(f64, f64); 2]>, // what is left, and when that was
    began: Option<Instant>,
}

/// Whoever has an IPv6 address has all of its /64.
fn network(who: IpAddr) -> IpAddr {
    match who.to_canonical() {
        IpAddr::V6(six) => IpAddr::V6((u128::from(six) >> 64 << 64).into()),
        four => four,
    }
}

impl Limits {
    pub fn allows(&mut self, who: IpAddr, writes: bool) -> bool {
        let now = self.began.get_or_insert_with(Instant::now).elapsed().as_secs_f64();
        self.allows_at(who, writes, now)
    }
    fn allows_at(&mut self, who: IpAddr, writes: bool, now: f64) -> bool {
        let who = network(who);
        if self.known.len() >= MOST_ADDRESSES && !self.known.contains_key(&who) {
            self.known.retain(|_, both| both.iter().any(|(_, at)| now - at < FORGET));
            if self.known.len() >= MOST_ADDRESSES {
                return false;
            }
        }
        let both = self.known.entry(who).or_insert([(READS.0, now), (WRITES.0, now)]);
        let (left, at) = &mut both[writes as usize];
        let (most, every) = if writes { WRITES } else { READS };
        *left = (*left + (now - *at) / every).min(most);
        *at = now;
        if *left < 1.0 {
            return false;
        }
        *left -= 1.0;
        true
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn too_often() {
        let mut limits = Limits::default();
        let one: IpAddr = "2001:db8::1".parse().unwrap();
        let same: IpAddr = "2001:db8::ffff:2".parse().unwrap();
        let other: IpAddr = "192.0.2.1".parse().unwrap();
        assert!((0..30).all(|i| limits.allows_at(if i % 2 == 0 { one } else { same }, true, 0.0)));
        assert!(!limits.allows_at(one, true, 0.0));
        assert!(limits.allows_at(one, false, 0.0) && limits.allows_at(other, true, 0.0));
        assert!(!limits.allows_at(one, true, 29.0));
        assert!(limits.allows_at(one, true, 31.0) && !limits.allows_at(one, true, 31.0));
    }
}
