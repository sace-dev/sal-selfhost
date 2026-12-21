/// The lifecycle state of one ring key.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum KeyStatus {
    /// Seals and opens.
    Active,
    /// Opens only.
    Retired,
    /// Neither; the key bytes are gone.
    Revoked,
}
impl KeyStatus {
    /// The stable code (`0` active, `1` retired, `2` revoked).
    #[must_use]
    pub fn status_code(self) -> i64 {
        match self {
            Self::Active => 0,
            Self::Retired => 1,
            Self::Revoked => 2,
        }
    }
}
/// One versioned key.
struct RingKey {
    status: KeyStatus,
    key: Zeroizing<Vec<u8>>,
}
/// A key ring: its policy, AEAD algorithm and keys by id.
pub struct KeyRingState {
    policy: Policy,
    aead: Aead,
    keys: BTreeMap<u64, RingKey>,
    active: Option<u64>,
}
/// Every open key ring.
static RINGS: HandleTable<KeyRingState> = HandleTable::new();
// @sace-calls len
/// The number of open key rings.
pub(crate) fn ring_count() -> i64 {
    i64::try_from(RINGS.len()).unwrap_or(i64::MAX)
}
