//! Frame roots. Slots come first, then one root for each call that owns its result.
use super::{
    Result,
    frame::{Frame, checked, get},
    number,
};
impl Frame<'_> {
    pub(super) fn register_root(&mut self, index: &str, policy: &str) -> Result<()> {
        let slot = get(&self.slots, index)?;
        let mode = number(policy)?;
        if !(1..=5).contains(&mode) || self.policies.insert(slot, mode).is_some() {
            return Err("bad root".into());
        }
        if mode > 1 {
            let mode = if mode == 5 && self.wide_slots.contains(&slot) { 6 } else { mode };
            let pointer = checked(self.body.address(slot))?;
            let key = self.literal(number(index)? * 8 + mode)?;
            self.helper("sal_dev_secret_address", &[self.roots, key, pointer])?;
        }
        Ok(())
    }

    pub(super) fn root_call(&mut self, result: i64) -> Result<i64> {
        let key = self.literal(self.call_root(self.calls.len())? * 8)?;
        self.calls.push(self.values.len());
        self.helper("sal_dev_assign", &[self.roots, key, result])
    }

    fn call_root(&self, position: usize) -> Result<i64> {
        let position = i64::try_from(position).map_err(|_| "too many roots")?;
        Ok(self.first_call + position)
    }

    // Blocks are emitted in lexical order, so a scope owns everything defined
    // since it opened. Managed values that leave it were retained elsewhere.
    pub(super) fn release_scope(&mut self, slot: &str, value: &str) -> Result<()> {
        let slot: usize = slot.parse().map_err(|_| "bad scope slot")?;
        let value: usize = value.parse().map_err(|_| "bad scope value")?;
        let opened = self.slots.get(slot..).ok_or("bad scope slot")?;
        let rooted = |handle: &i64| self.policies.contains_key(handle);
        if let (Some(first), Some(last)) = (opened.iter().position(rooted), opened.iter().rposition(rooted)) {
            let start = i64::try_from(slot + first).map_err(|_| "too many slots")?;
            let end = i64::try_from(slot + last + 1).map_err(|_| "too many slots")?;
            self.release_range(start, end)?;
        }
        let first = self.calls.partition_point(|&defined| defined < value);
        if first < self.calls.len() {
            self.release_range(self.call_root(first)?, self.call_root(self.calls.len())?)?;
        }
        Ok(())
    }

    fn release_range(&mut self, start: i64, end: i64) -> Result<()> {
        let (start, end) = (self.literal(start)?, self.literal(end)?);
        let release = *self.helpers.get("sal_dev_release").ok_or("missing frame helper")?;
        checked(self.body.call(release, &[self.roots, start, end], false)).map(drop)
    }
}
