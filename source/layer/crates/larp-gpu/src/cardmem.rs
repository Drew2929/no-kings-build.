//! The card's memory as one budget for the whole layer: what the system
//! allows, what the layer aims to stay under, and what each pool may be
//! asked to give up for it.
//!
//! The system accounts a budget of the card's own memory to the process and
//! does not refuse what goes past it: it moves the excess to the PC's
//! memory, the card then reads it from there, and frames take seconds until
//! the device is removed (two release runs on a card with a budget of
//! 7.1 GB, as a Series S: 11.8 and 13.6 GB in use at the removal). Nothing
//! of the title's sizes itself by the host's card (its budgets are constants
//! by console), so the bound is the layer's to keep. `crate::hostmem` is
//! the account of what each pool holds; this module is what is done with it.
//!
//! **The figures.** The system's budget and use ([`figures`]) are asked once
//! a frame and held: every reader in a frame goes by the same figures, and
//! a copy made on a title thread costs no call into the system. The launch
//! may name a lower budget (`larp run --card-budget`, [`ask`]): for a
//! card other programs share, and for a run on a large card that is to
//! behave as a small one.
//!
//! **The target** is the budget less a margin ([`Figures::target`]): the
//! system's budget moves by hundreds of MB while a title runs, and what no
//! pool names (the runtime's and the driver's own) grows with it. The layer
//! aims to keep the use at or under the target.
//!
//! **The classes.** A pool is of one class ([`Class`]), which says what is
//! done with it when the use nears the target, in this order:
//! - a cache is dropped (the kept mip textures, `crate::mips` `Store::trim`;
//!   free space of the layer's heaps);
//! - what can be placed in the PC's memory instead is placed there
//!   ([`may_place`], asked when a copy is made);
//! - the title's own demand is left to the title, which bounds it by its
//!   stream budget: that budget stepped down while the world ran had the
//!   title retry refused loads tens of thousands of times a frame and shed
//!   slowly, so nothing here moves it; the player can ask for coarser
//!   streamed textures (the texture detail, [`ask_texture_drop`]), which the
//!   title then streams by its own level choice;
//! - the rest is required and is never refused.
//!
//! What was given up is counted in every build and said with the account's
//! line ([`line`]).

use std::sync::Mutex;
use std::sync::atomic::{AtomicU64, Ordering::Relaxed};
use std::time::{Duration, Instant};

use crate::hostmem::Pool;

/// What may be done with a pool's memory when the use nears the target
/// (module comment), in the order it is done.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(usize)]
pub(crate) enum Class {
    /// Held to save work, made again from what the title or the layer still
    /// has: dropped first.
    Cache = 0,
    /// On the card for speed, with a variant in the PC's memory.
    Placeable,
    /// What the title streams, bounded by its own stream budget.
    TitleDemand,
    /// What the title's frame cannot do without.
    Required,
}

/// Every class, in [`Class`]'s order, with its name in the line.
pub(crate) const CLASSES: [(Class, &str); 4] = [
    (Class::Cache, "cache"),
    (Class::Placeable, "placeable"),
    (Class::TitleDemand, "the title's streaming"),
    (Class::Required, "required"),
];

/// The class of `pool`'s memory on the card. The streamed textures are two
/// classes in one pool: the kept ones are a cache, counted apart by the
/// caller (`crate::mips::kept_bytes`).
pub(crate) fn class(pool: Pool) -> Class {
    match pool {
        Pool::Streamed | Pool::Geometry => Class::TitleDemand,
        Pool::Copies | Pool::Bind => Class::Placeable,
        Pool::Textures
        | Pool::FedHeap
        | Pool::RayTracing
        | Pool::FrameGen
        | Pool::Sharpen
        | Pool::Upload
        | Pool::ReadBack
        | Pool::Diagnostics
        | Pool::AliasPool => Class::Required,
    }
}

/// The budget the launch asked for, in bytes; 0: the system's.
static ASKED: AtomicU64 = AtomicU64::new(0);

/// The launch names a budget of the card's memory (`larp run
/// --card-budget`), in bytes: it takes the place of the system's where it
/// is lower. Call before the title runs.
pub fn ask(budget: Option<u64>) {
    ASKED.store(budget.unwrap_or(0), Relaxed);
    if let Some(b) = budget {
        tracing::info!("card memory: budget {} MB (--card-budget); the lower of it and the system's holds", b >> 20);
    }
}

/// The card's memory as the layer goes by it, in bytes.
#[derive(Debug, Clone, Copy)]
pub(crate) struct Figures {
    /// The budget: the system's, or the launch's where that is lower.
    pub(crate) budget: u64,
    /// The system's own budget.
    pub(crate) system: u64,
    /// The card's own memory in use, by the system's count.
    pub(crate) used: u64,
}

impl Figures {
    /// What the layer aims to stay under: the budget less a sixteenth of
    /// it, at least [`MARGIN_LEAST`].
    pub(crate) fn target(&self) -> u64 {
        self.budget.saturating_sub((self.budget / 16).max(MARGIN_LEAST))
    }

    /// The free space the streamed textures' heaps are held at while the
    /// use is near the target (`crate::mips` `Store::trim`): what the
    /// textures of the next frames take with no heap made. A sixteenth of
    /// the budget, between [`RESERVE_LEAST`] and [`RESERVE_MOST`].
    pub(crate) fn reserve(&self) -> u64 {
        (self.budget / 16).clamp(RESERVE_LEAST, RESERVE_MOST)
    }
}

/// The least margin between the budget and the target.
const MARGIN_LEAST: u64 = 256 << 20;
/// The bounds of [`Figures::reserve`].
const RESERVE_LEAST: u64 = 256 << 20;
const RESERVE_MOST: u64 = 1 << 30;

/// How long figures are held when no frame begins (a load).
const HELD: Duration = Duration::from_millis(50);

/// The last look at the system: the frame and the time of it, what it
/// gave, and the bytes of the streamed textures' heaps then; and what was
/// allowed against the budget since ([`admit`]).
struct Look {
    frame: u64,
    at: Option<Instant>,
    figures: Option<Figures>,
    heaps: u64,
    /// The bytes [`may_place`] allowed, and reservations committed, since
    /// this look (the use of the next look has them).
    placed_since: u64,
    /// The bytes of [`Reservation`]s whose heaps are being made: kept
    /// across a look, until each is committed or given back.
    in_flight: u64,
    /// The automatic dump's state ([`auto_dump_step`]).
    dump: Dump,
}

static LOOK: Mutex<Look> = Mutex::new(Look {
    frame: 0,
    at: None,
    figures: None,
    heaps: 0,
    placed_since: 0,
    in_flight: 0,
    dump: Dump { p: 0.0, at: None },
});

impl Look {
    /// What a new look does to the charges: what was placed since the last is
    /// in the use now; reservations in flight are not, and stay.
    fn reset_charges(&mut self) {
        self.placed_since = 0;
    }

    /// A reservation's heap is in: its bytes count as placed this frame.
    fn commit(&mut self, bytes: u64) {
        self.in_flight = self.in_flight.saturating_sub(bytes);
        self.placed_since = self.placed_since.saturating_add(bytes);
    }

    /// A reservation given back: only its own bytes.
    fn cancel(&mut self, bytes: u64) {
        self.in_flight = self.in_flight.saturating_sub(bytes);
    }
}

fn lock_look() -> std::sync::MutexGuard<'static, Look> {
    LOOK.lock().unwrap_or_else(std::sync::PoisonError::into_inner)
}

/// Asks the system again at the first call of a frame (and after [`HELD`]
/// where none begins), with the lock held.
fn refresh(l: &mut Look, host: &crate::host::Host) {
    let frame = crate::frame::current();
    if l.at.is_some_and(|at| l.frame == frame && at.elapsed() < HELD) {
        return;
    }
    let asked = ASKED.load(Relaxed);
    l.figures = host.video_memory().map(|[system, used, ..]| Figures {
        budget: if asked == 0 { system } else { system.min(asked) },
        system,
        used,
    });
    l.heaps = crate::texheap::bytes().map_or(0, |[heaps, _]| heaps);
    l.reset_charges();
    (l.frame, l.at) = (frame, Some(Instant::now()));
    add(LOOKS, 1);
    if l.figures.is_some_and(|f| f.used > f.target()) {
        add(LOOKS_OVER, 1);
    }
    if let Some(f) = l.figures {
        auto_dump_step(&mut l.dump, f, Instant::now());
    }
}

/// The automatic dump (`LARP_AUTO_DUMP=1`; off by default): a slow control
/// of the streamed textures' detail by the card's memory. While the card's
/// own memory in use is within [`DUMP_NEAR`] of the target, a share `p` of
/// the way to "every streamed texture one level coarser" grows, a level
/// in [`DUMP_IN`], up to [`DUMP_LEVELS`] levels; while the use is more than [`DUMP_ROOM`] under the
/// target it shrinks, the whole way in [`DUMP_OUT`]; between the two it
/// holds. The share is taken from the far textures first ([`auto_drop`]):
/// the nearest are the last to lose their finest level and the first to get
/// it back, and the title's own jobs drop and stream the levels ring by ring
/// instead of all at once (the first version took the level from every
/// texture at once and gave it back at once after 60 s: 12 to 16 frames over
/// 100 ms in the minute after each end, and the use was back in 10 minutes).
/// The stream budget is not moved (module comment).
struct Dump {
    /// The share now, 0 to [`DUMP_LEVELS`].
    p: f32,
    /// When the last step was.
    at: Option<Instant>,
}

/// How near the target ([`Figures::target`]) the use is for the share to grow.
const DUMP_NEAR: u64 = 256 << 20;
/// How far under the target the use is for the share to shrink.
const DUMP_ROOM: u64 = 1024 << 20;
/// The most levels the dump takes: the share goes from 0 to this. (One level
/// was not enough with a budget of 13.4 GB: the use stayed 150 to 450 MB over
/// the target through the fast streaming stretches, at 14 to 18 fps.)
const DUMP_LEVELS: f32 = 2.0;
/// The time the share takes over one level, growing and shrinking.
const DUMP_IN: Duration = Duration::from_secs(60);
const DUMP_OUT: Duration = Duration::from_secs(180);

/// The share in thousandths, for the title's threads ([`auto_drop`]).
static AUTO_SHARE: AtomicU64 = AtomicU64::new(0);

/// Whether the automatic dump is on (`LARP_AUTO_DUMP`, read once).
fn auto_dump_on() -> bool {
    static ON: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ON.get_or_init(|| {
        let on = std::env::var("LARP_AUTO_DUMP")
            .is_ok_and(|v| matches!(v.trim().to_ascii_lowercase().as_str(), "1" | "on" | "true" | "yes"));
        if on {
            tracing::info!(
                "card memory: automatic dump on (LARP_AUTO_DUMP): within {} MB of the target (the budget less a sixteenth), streamed textures go \
                 one level coarser from the farthest inward, all in {} s; with {} MB of room they come back in {} s",
                DUMP_NEAR >> 20,
                DUMP_IN.as_secs(),
                DUMP_ROOM >> 20,
                DUMP_OUT.as_secs()
            );
        }
        on
    })
}

/// One look's step of the automatic dump, with the look's lock held.
fn auto_dump_step(d: &mut Dump, f: Figures, now: Instant) {
    if !auto_dump_on() {
        return;
    }
    let before = d.p;
    dump_next(d, f, now);
    AUTO_SHARE.store((d.p * 1000.0) as u64, Relaxed);
    let (was, is) = (before > 0.0, d.p > 0.0);
    if !was && is {
        add(DUMPS, 1);
        tracing::info!("card memory: automatic dump begins: in use {} MB of a budget of {} MB", f.used >> 20, f.budget >> 20);
    } else if was && !is {
        tracing::info!("card memory: automatic dump ends: in use {} MB of a budget of {} MB", f.used >> 20, f.budget >> 20);
    } else if before.floor() != d.p.floor() && d.p > before {
        tracing::info!(
            "card memory: automatic dump: every streamed texture {} level(s) coarser now: in use {} MB of a budget of {} MB",
            d.p.floor(),
            f.used >> 20,
            f.budget >> 20
        );
    } else if before.ceil() != d.p.ceil() && d.p < before && d.p > 0.0 {
        tracing::info!(
            "card memory: automatic dump: back to at most {} level(s): in use {} MB of a budget of {} MB",
            d.p.ceil(),
            f.used >> 20,
            f.budget >> 20
        );
    }
}

/// Moves the share by the time since the last step. A step after a long gap
/// (no look for a while) counts as one second at most.
fn dump_next(d: &mut Dump, f: Figures, now: Instant) {
    let dt = d.at.map_or(0.0, |at| now.saturating_duration_since(at).as_secs_f32().min(1.0));
    d.at = Some(now);
    // Against the target, not the budget: past the target the layer gives up
    // what it keeps and holds the heaps' free space down, and that work is
    // where the frames over 100 ms come from (a run with a budget of 13.4 GB:
    // 4 to 6 of them in five minutes under the target of 12.6 GB, 22 to 26
    // at it, with the use still 600 MB under the budget).
    let target = f.target();
    if f.used.saturating_add(DUMP_NEAR) >= target {
        d.p = (d.p + dt / DUMP_IN.as_secs_f32()).min(DUMP_LEVELS);
    } else if f.used.saturating_add(DUMP_ROOM) < target {
        d.p = (d.p - dt / DUMP_OUT.as_secs_f32()).max(0.0);
    }
}

/// For the title's band choice: the levels the automatic dump takes now from
/// a streamed texture whose distance term is `xr` times the nearest band's
/// threshold: 0 with no share. The bands' thresholds are four times apart,
/// so 16 is where the coarsest band begins (nothing to take there) and 0 is
/// every texture: the first level's cut falls from 16 to 0 as the share goes
/// from 0 to 1 (as the square of what is left, which spends about as long
/// in each of the three rings), and the second level's the same way as the
/// share goes from 1 to 2.
pub fn auto_drop(xr: f32) -> u32 {
    let p = AUTO_SHARE.load(Relaxed) as f32 / 1000.0;
    if p <= 0.0 {
        return 0;
    }
    u32::from(xr >= cut_of(p.min(1.0))) + u32::from(p > 1.0 && xr >= cut_of(p - 1.0))
}

fn cut_of(p: f32) -> f32 {
    let left = (1.0 - p).clamp(0.0, 1.0);
    16.0 * left * left
}

/// The figures of this frame and the streamed textures' heaps' bytes at the
/// look that gave them ([`refresh`]). `None`: the system reports none,
/// or no host is made yet (the frame line's telemetry asks too, and must
/// not make one).
fn look() -> (Option<Figures>, u64) {
    // Before the look is kept: a later caller with a host gets its own.
    let Some(host) = crate::host::host_if_initialized() else {
        return (None, 0);
    };
    let mut l = lock_look();
    refresh(&mut l, host);
    (l.figures, l.heaps)
}

/// The card's memory as the layer goes by it this frame; `None`: the
/// system reports no figures.
pub(crate) fn figures() -> Option<Figures> {
    look().0
}

/// The texture detail the player asked for (`larp_game` `settings.rs`
/// `Target::TextureDetail`): how many levels below the title's choice every
/// streamed texture is asked for, 0 to 2. The title's own band choice is
/// replaced whole by one that takes this many bands off its answer
/// (`apps/larp` `hooks.rs` `stream_band`); the title then drops the
/// levels through its own jobs and sets its own views. Textures loaded
/// whole with their resource have no bands and keep every level.
static TEXTURE_DROP: AtomicU64 = AtomicU64::new(0);

/// Whether the title's band choice is the layer's (`stream_band` placed).
static TEXTURE_DROP_PLACED: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

/// The player's texture detail: `levels` below the title's choice.
pub fn ask_texture_drop(levels: u32) {
    let levels = levels.min(MOST_TEXTURE_DROP);
    if TEXTURE_DROP.swap(u64::from(levels), Relaxed) != u64::from(levels) {
        tracing::info!("card memory: streamed textures {levels} levels below the title's choice");
    }
}

/// The most levels [`ask_texture_drop`] takes: the bands are four, and the
/// coarsest stays.
const MOST_TEXTURE_DROP: u32 = 2;

/// The levels below the title's choice; read at every band the title
/// chooses.
pub fn texture_drop() -> u32 {
    TEXTURE_DROP.load(Relaxed) as u32
}

/// The title's band choice is the layer's: [`ask_texture_drop`] reaches it.
pub fn texture_drop_placed() {
    TEXTURE_DROP_PLACED.store(true, Relaxed);
}

/// The texture detail's line for the menu: empty when it takes effect.
pub fn texture_drop_status() -> String {
    if TEXTURE_DROP_PLACED.load(Relaxed) {
        String::new()
    } else {
        larp_core::i18n::text("status.texture_drop_inactive").to_owned()
    }
}

/// Whether the streamed textures' heaps may grow by `bytes`: the use, with
/// what those heaps grew by since the frame's look, stays at or under the
/// target. With no figures, they may.
pub(crate) fn may_grow(bytes: u64) -> bool {
    let (Some(f), at_look) = look() else { return true };
    let grown = crate::texheap::bytes().map_or(0, |[heaps, _]| heaps.saturating_sub(at_look));
    f.used + grown + bytes <= f.target()
}

/// Whether a copy of title memory of `bytes` may be made in the card's
/// memory instead of the PC's (`crate::shadow`): with it the use stays
/// under four fifths of the budget. Copies are made as the world loads,
/// before its textures and targets are on the card: the fifth is theirs.
/// With no figures, it may. What was allowed since the frame's look is
/// counted with the use: a load makes many copies between two looks.
pub(crate) fn may_place(bytes: u64) -> bool {
    !matches!(admit(bytes, false), Admit::Refused)
}

/// What [`admit`] said.
#[derive(Debug, PartialEq, Eq)]
enum Admit {
    Granted,
    Refused,
    NoFigures,
}

/// The look refreshed, the room checked and the bytes charged, under one
/// hold of `LOOK` (never held across a heap's making): to the frame's
/// placements, or `in_flight` for a [`Reservation`].
fn admit(bytes: u64, in_flight: bool) -> Admit {
    let Some(host) = crate::host::host_if_initialized() else { return Admit::NoFigures };
    let mut l = lock_look();
    refresh(&mut l, host);
    admit_in(&mut l, bytes, in_flight)
}

/// [`admit`]'s check and charge, on a look already refreshed: the use, what
/// was allowed since the look and what is in flight stay under four fifths
/// of the budget.
fn admit_in(l: &mut Look, bytes: u64, in_flight: bool) -> Admit {
    let Some(f) = l.figures else { return Admit::NoFigures };
    let with = f.used.saturating_add(l.placed_since).saturating_add(l.in_flight).saturating_add(bytes);
    if with > f.budget / 10 * 8 {
        return Admit::Refused;
    }
    if in_flight {
        l.in_flight = l.in_flight.saturating_add(bytes);
    } else {
        l.placed_since = l.placed_since.saturating_add(bytes);
    }
    Admit::Granted
}

/// What [`reserve`] said.
pub(crate) enum Reserve {
    Granted(Reservation),
    Refused,
    NoFigures,
}

/// Room for a heap of `bytes` about to be made for copies of title memory
/// (`crate::ownedslab`), held against the budget as [`may_place`] counts it.
/// Unlike `may_place`, no figures means no.
pub(crate) fn reserve(bytes: u64) -> Reserve {
    match admit(bytes, true) {
        Admit::Granted => Reserve::Granted(Reservation { bytes }),
        Admit::Refused => Reserve::Refused,
        Admit::NoFigures => Reserve::NoFigures,
    }
}

/// A heap's bytes held against the budget while it is made: counted across
/// a look (`in_flight`), then charged to the frame's placements when the heap
/// is in ([`Reservation::commit`]), or given back when dropped (the heap was
/// not made or not wanted, or the maker unwound).
#[must_use]
pub(crate) struct Reservation {
    bytes: u64,
}

impl Reservation {
    /// The heap is in: its bytes count as placed this frame, until the next
    /// look sees them in the use.
    pub(crate) fn commit(mut self) {
        lock_look().commit(self.bytes);
        self.bytes = 0;
    }
}

impl Drop for Reservation {
    fn drop(&mut self) {
        if self.bytes > 0 {
            lock_look().cancel(self.bytes);
            crate::ahead::count(crate::ahead::counter::COPY_CANCELLED);
        }
    }
}

/// Whether the host copies of the title's alias pool share memory as the
/// title's resources share pages (`crate::poolheap`): on a card whose
/// budget is under [`SHARE_UNDER`]. Sharing saves memory and nothing else,
/// so a card with room keeps a host copy of its own for each resource.
/// `LARP_ALIAS_SHARE=1` or `0` says it for the run, whatever the card.
pub(crate) fn share_pool() -> bool {
    static ASKED: std::sync::LazyLock<Option<bool>> =
        std::sync::LazyLock::new(|| match std::env::var("LARP_ALIAS_SHARE").as_deref() {
            Ok("1") => Some(true),
            Ok("0") => Some(false),
            _ => None,
        });
    // By the first figures there are, and then for the run: the budget
    // moves while the title runs, and a pool laid out is not taken apart.
    static BY_BUDGET: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    ASKED.unwrap_or_else(|| match BY_BUDGET.get() {
        Some(&share) => share,
        None => {
            if crate::host::is_uma_if_ready() {
                *BY_BUDGET.get_or_init(|| true)
            } else {
                figures().is_some_and(|f| *BY_BUDGET.get_or_init(|| f.budget < SHARE_UNDER))
            }
        }
    })
}

/// The budget under which the alias pool's host copies share memory
/// ([`share_pool`]): as a Series S, with a host copy each, the layer held
/// 9.4 to 9.7 GB on the card. (The system's budget is under the card's
/// size: a card of 10 GB has about 9.)
const SHARE_UNDER: u64 = 10 << 30;

// What was given up and what went past the target, since the last line.
const LOOKS: usize = 0;
const LOOKS_OVER: usize = 1;
/// Kept textures dropped for the target, and their bytes.
pub(crate) const KEPT_DROPPED: usize = 2;
pub(crate) const KEPT_DROPPED_BYTES: usize = 3;
/// Textures placed in a heap made past the target (no room in the heaps
/// there were), and textures larger than a heap, given one of their own.
pub(crate) const PAST_TARGET: usize = 4;
pub(crate) const OWN_HEAP: usize = 5;
/// Streamed textures placed; those of them placed on 4 KiB, and the bytes
/// that took less than the default alignment would have
/// (`crate::texheap`).
pub(crate) const PLACED: usize = 6;
pub(crate) const PLACED_SMALL: usize = 7;
pub(crate) const PLACED_SMALL_SAVED: usize = 8;
/// Automatic dumps begun ([`auto_dump_step`]).
const DUMPS: usize = 9;
const COUNTS: usize = 10;

static COUNT: [AtomicU64; COUNTS] = [const { AtomicU64::new(0) }; COUNTS];

/// Counts `n` of `what` (one of the constants above).
pub(crate) fn add(what: usize, n: u64) {
    COUNT[what].fetch_add(n, Relaxed);
}

/// The budget's part of the account's line (`crate::hostmem` `line`), with
/// `kept` bytes of kept textures and the account `a`; the counts are since
/// the last call.
pub(crate) fn line(a: &crate::hostmem::Account, kept: u64) -> String {
    let c: [u64; COUNTS] = std::array::from_fn(|i| COUNT[i].swap(0, Relaxed));
    let mb = |b: u64| b >> 20;
    let Some(f) = figures() else {
        return "; the card's budget: the system reports no figures, so nothing is bounded".to_owned();
    };
    let mut by = [0u64; CLASSES.len()];
    for (pool, bytes) in a.largest(crate::hostmem::Place::Card) {
        by[class(pool) as usize] += bytes;
    }
    // The kept textures are the streamed pool's cache; the heaps' free
    // space is nobody's.
    let kept = kept.min(by[Class::TitleDemand as usize]);
    by[Class::TitleDemand as usize] -= kept;
    by[Class::Cache as usize] += kept + a.free[crate::hostmem::Place::Card as usize];
    let named: u64 = by.iter().sum();
    by[Class::Required as usize] += f.used.saturating_sub(named);
    let classes = CLASSES.iter().map(|&(class, name)| format!("{name} {}", mb(by[class as usize]))).collect::<Vec<_>>().join(", ");
    let heaps = crate::texheap::blocks().map_or(String::new(), |[blocks, pooled, all]| {
        format!(
            "; the streamed textures' heaps: {blocks} of {} MB, {} MB in heaps of one texture",
            mb(crate::texheap::block()),
            mb(all.saturating_sub(pooled))
        )
    });
    format!(
        "; the card's budget: target {} of a budget of {}{}, the use {} it by {}; by class: {classes} (what no pool names \
         is with the required){heaps}; since the last line: {} of {} looks over the target, {} kept textures dropped for \
         it ({} MB), {} textures placed in a heap made past it, {} given a heap of their own; of {} streamed textures \
         placed {} on 4 KiB, {} MB less than at 64 KiB",
        mb(f.target()),
        mb(f.budget),
        if f.budget < f.system { " (--card-budget)" } else { "" },
        if f.used > f.target() { "over" } else { "under" },
        mb(f.used.abs_diff(f.target())),
        c[LOOKS_OVER],
        c[LOOKS],
        c[KEPT_DROPPED],
        mb(c[KEPT_DROPPED_BYTES]),
        c[PAST_TARGET],
        c[OWN_HEAP],
        c[PLACED],
        c[PLACED_SMALL],
        mb(c[PLACED_SMALL_SAVED]),
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A look with a budget of 1,000 MB, 700 MB in use: four fifths leave 100 MB.
    fn look() -> Look {
        let figures = Some(Figures { budget: 1000 << 20, system: 1000 << 20, used: 700 << 20 });
        Look {
            frame: 0,
            at: None,
            figures,
            heaps: 0,
            placed_since: 0,
            in_flight: 0,
            dump: Dump { p: 0.0, at: None },
        }
    }

    #[test]
    fn no_figures_admit_nothing_to_reserve() {
        let mut l = look();
        l.figures = None;
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::NoFigures);
        assert_eq!((l.placed_since, l.in_flight), (0, 0));
    }

    /// What is placed and what is in flight both count; the last 16 MiB go once.
    #[test]
    fn the_last_room_is_granted_once() {
        let mut l = look();
        assert_eq!(admit_in(&mut l, 84 << 20, false), Admit::Granted);
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::Granted);
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::Refused);
        assert_eq!(admit_in(&mut l, 1, false), Admit::Refused);
        assert_eq!((l.placed_since, l.in_flight), (84 << 20, 16 << 20));
    }

    /// A look clears what was placed since the last (the use now has it), not what is in flight.
    #[test]
    fn in_flight_bytes_outlive_a_look() {
        let mut l = look();
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::Granted);
        assert_eq!(admit_in(&mut l, 16 << 20, false), Admit::Granted);
        l.reset_charges();
        assert_eq!((l.placed_since, l.in_flight), (0, 16 << 20));
        assert_eq!(admit_in(&mut l, 84 << 20, false), Admit::Granted);
        assert_eq!(admit_in(&mut l, 1, false), Admit::Refused);
    }

    /// A reservation committed after a look moves its bytes from in flight to placed; one given
    /// back takes only its own bytes.
    #[test]
    fn a_reservation_commits_or_cancels_its_own_bytes() {
        let mut l = look();
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::Granted);
        assert_eq!(admit_in(&mut l, 16 << 20, true), Admit::Granted);
        l.reset_charges();
        l.commit(16 << 20);
        assert_eq!((l.placed_since, l.in_flight), (16 << 20, 16 << 20));
        l.cancel(16 << 20);
        assert_eq!((l.placed_since, l.in_flight), (16 << 20, 0));
    }

    fn fig(used_mb: u64) -> Figures {
        Figures { budget: 14000 << 20, system: 14000 << 20, used: used_mb << 20 }
    }

    #[test]
    fn the_share_grows_near_the_budget_holds_between_and_shrinks_with_room() {
        let mut d = Dump { p: 0.0, at: None };
        let t0 = Instant::now();
        // The first step only sets the clock.
        dump_next(&mut d, fig(13000), t0);
        assert_eq!(d.p, 0.0);
        // Near the target (13,125 MB of a budget of 14,000): a sixtieth a second.
        for s in 1..=30 {
            dump_next(&mut d, fig(13000), t0 + Duration::from_secs(s));
        }
        assert!((d.p - 0.5).abs() < 0.01, "{}", d.p);
        // Between near and room: held.
        dump_next(&mut d, fig(12500), t0 + Duration::from_secs(31));
        assert!((d.p - 0.5).abs() < 0.01);
        // With room: back, three times as slowly.
        for s in 32..=61 {
            dump_next(&mut d, fig(12000), t0 + Duration::from_secs(s));
        }
        assert!((d.p - (0.5 - 30.0 / 180.0)).abs() < 0.01, "{}", d.p);
        // A long gap counts as a second, and the share stays within 0 to 1.
        dump_next(&mut d, fig(13900), t0 + Duration::from_secs(1000));
        assert!(d.p < 0.36);
        for s in 1001..=1200 {
            dump_next(&mut d, fig(13900), t0 + Duration::from_secs(s));
        }
        assert_eq!(d.p, DUMP_LEVELS);
    }

    #[test]
    fn the_cut_comes_in_from_the_coarsest_band_to_every_texture() {
        assert_eq!(cut_of(0.0), 16.0);
        assert_eq!(cut_of(0.5), 4.0);
        assert_eq!(cut_of(1.0), 0.0);
        assert!(cut_of(0.25) > cut_of(0.75));
    }

}
