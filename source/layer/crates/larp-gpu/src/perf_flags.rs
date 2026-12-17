//! Environment-variable feature flags for GPU CPU-overhead optimizations,
//! for A/B tests without rebuilding. Most default to ON (set `<FLAG>=0` or
//! `<FLAG>=off` to disable one, [`env_bool`]); those still on trial default
//! to OFF (set `<FLAG>=1`, [`env_bool_off`]). Each says its state once, at
//! info level.

use std::sync::OnceLock;

#[inline]
pub(crate) fn env_bool(cell: &OnceLock<bool>, var: &str, label: &str) -> bool {
    *cell.get_or_init(|| {
        let on = flag_on(std::env::var_os(var).as_deref());
        tracing::info!(on, "perf: {label} ({var})");
        on
    })
}

/// Whether a flag's value leaves its optimization on: unset, or anything but
/// `0` / `off`. The value is trimmed first: `set LARP_OPT_COPY_BATCH=0 ` in a
/// `.cmd` keeps the space, and the switch must still turn the path off.
fn flag_on(value: Option<&std::ffi::OsStr>) -> bool {
    value
        .and_then(|v| v.to_str())
        .map(str::trim)
        .is_none_or(|v| v != "0" && !v.eq_ignore_ascii_case("off"))
}

/// A switch that is off by default, read with `larp_core::switch`'s words
/// and said once at info level.
#[inline]
pub(crate) fn env_bool_off(cell: &OnceLock<bool>, var: &str, label: &str) -> bool {
    *cell.get_or_init(|| {
        let on = larp_core::switch::on(var);
        tracing::info!(on, "perf: {label} ({var})");
        on
    })
}

#[inline]
pub(crate) fn fast_heap_tables() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(&ON, "LARP_FAST_HEAP_TABLES", "fast heap table cache")
}

#[inline]
pub(crate) fn opt_copy_batch() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(&ON, "LARP_OPT_COPY_BATCH", "copy-upload batching & coalescing")
}

#[inline]
pub(crate) fn opt_view_mirror() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(&ON, "LARP_OPT_VIEW_MIRROR", "descriptor view mirror fast path")
}

#[inline]
pub(crate) fn opt_list_reuse() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(&ON, "LARP_OPT_LIST_REUSE", "command-list reset/recycle fast path")
}

#[inline]
pub(crate) fn opt_release_held() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(
        &ON,
        "LARP_OPT_RELEASE_HELD",
        "non-blocking release_held + bounded COM reaper",
    )
}

#[inline]
pub(crate) fn opt_skip_untouched_lists() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool(
        &ON,
        "LARP_OPT_SKIP_UNTOUCHED_LISTS",
        "skip submitting untouched title command lists",
    )
}

/// `LARP_UPLOAD_SINGLEFLIGHT=1` (off by default): of the threads that find no upload arena with room
/// (`texevents::upload_then`), one makes it and the others wait for it, not each their own (a
/// burst of 12 to 14 heaps of 128 MiB, 1.6 s of `CreateHeap`, nearly all let go again).
#[inline]
pub(crate) fn upload_singleflight() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool_off(&ON, "LARP_UPLOAD_SINGLEFLIGHT", "one upload arena made at a time")
}

/// `LARP_UPLOAD_AHEAD=1` (off by default): the next upload arena of `texevents` is made on a thread
/// of its own when the current one is three quarters used, and a heap of `crate::heaps` for upload
/// memory is made ahead when no other has a 32 MiB piece free.
#[inline]
pub(crate) fn upload_ahead() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool_off(&ON, "LARP_UPLOAD_AHEAD", "upload memory made ahead and kept")
}

/// `LARP_COPIES_PLACED=1` (off by default): the card's copies of buffer
/// objects (`Shadow::uploaded_copy`) are placed with other copies in heaps of
/// `crate::ownedslab`, made ahead by `crate::ahead`'s thread, instead of each
/// a committed buffer made resident at a title thread's bind; and no copy's
/// heap is made on the thread that places a copy.
#[inline]
pub(crate) fn copies_placed() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool_off(&ON, "LARP_COPIES_PLACED", "copies placed in heaps made ahead")
}

#[cfg(test)]
mod tests {
    use super::flag_on;
    use std::ffi::OsStr;

    #[test]
    fn unset_or_other_values_leave_the_optimization_on() {
        assert!(flag_on(None));
        assert!(flag_on(Some(OsStr::new("1"))));
        assert!(flag_on(Some(OsStr::new("on"))));
        assert!(flag_on(Some(OsStr::new(""))));
    }

    #[test]
    fn zero_or_off_turn_it_off_even_with_spaces() {
        for v in ["0", "off", "OFF", "Off", "0 ", " 0", "off ", "\t0\r\n"] {
            assert!(
                !flag_on(Some(OsStr::new(v))),
                "{v:?} should turn the flag off"
            );
        }
    }
}

/// `LARP_EARLY_COPIES=1` (off by default until verified): the fed heap's
/// copies and the uploads of taken buffers and buffer objects go to the copy
/// queue as soon as 512 KiB wait (`crate::host::heap_early`), and the pieces'
/// bytes go up on the graphics queue (`Host::pieces_up`). Off: as before.
pub(crate) fn early_copies() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    *ON.get_or_init(|| {
        let on = std::env::var("LARP_EARLY_COPIES").is_ok_and(|v| v.trim() == "1");
        tracing::info!(on, "perf: copies sent early, pieces' bytes on the graphics queue (LARP_EARLY_COPIES)");
        on
    })
}

/// `LARP_NAME_ONCE=1`: a list notes a pipeline's name (for reports of slow
/// submissions) at its first hold of it only, not at every change of
/// pipeline (a lock and string compares a change).
pub(crate) fn name_once() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    *ON.get_or_init(|| {
        let on = std::env::var("LARP_NAME_ONCE").is_ok_and(|v| v.trim() == "1");
        tracing::info!(on, "perf: pipeline names noted once per list (LARP_NAME_ONCE)");
        on
    })
}

/// `LARP_COPIES_FREE=1` (off by default until verified; VIctory 51b): a heap made ahead for
/// copies after a buffer object's miss, or early, is not held against the card's budget, as
/// after an owned copy's miss (`crate::ownedslab::make_ahead`): the copy that misses is
/// committed on the title's draw thread and takes the same bytes with no budget asked, so a
/// refusal saved nothing and cost a kernel call per copy (117,660 of 261,196 in 46 minutes).
/// The bound of the heaps kept (twice the copies alive and the slack) still holds.
#[inline]
pub(crate) fn copies_free() -> bool {
    static ON: OnceLock<bool> = OnceLock::new();
    env_bool_off(&ON, "LARP_COPIES_FREE", "copy heaps after a buffer object's miss take no budget")
}
