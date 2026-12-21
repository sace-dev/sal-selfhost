impl<T> HandleTable<T> {
    /// An empty table; `const`, so tables can be plain `static`s.
    #[must_use]
    pub const fn new() -> Self {
        Self { inner: Mutex::new(HandleInner { next: 1, live: BTreeMap::new() }) }
    }

    /// The lock, recovering from poisoning: a panic inside a caller's closure cannot break the
    /// table's own structure (the map and counter are only changed outside caller code).
    fn lock(&self) -> MutexGuard<'_, HandleInner<T>> {
        self.inner.lock().unwrap_or_else(PoisonError::into_inner)
    }

    // @sace-calls lock
    /// Stores `val` under a fresh handle. Returns `0` (and drops `val`) only once all
    /// `i64::MAX` handles have been handed out.
    pub fn insert(&self, val: T) -> i64 {
        let mut inner = self.lock();
        let handle = inner.next;
        let Some(next) = handle.checked_add(1) else { return 0 };
        inner.next = next;
        inner.live.insert(handle, val);
        handle
    }

    // @sace-calls insert
    /// Stores `val` under a fresh handle written to `slot`; [`ERR_LIMIT`] on exhaustion.
    pub fn insert_out(&self, val: T, slot: &mut i64) -> i32 {
        match self.insert(val) {
            0 => ERR_LIMIT,
            handle => {
                *slot = handle;
                ERR_OK
            }
        }
    }

    // @sace-calls lock
    /// Runs `f` on the live value of `h`; `None` if `h` is not live.
    pub fn with<R>(&self, h: i64, f: impl FnOnce(&T) -> R) -> Option<R> {
        self.lock().live.get(&h).map(f)
    }

    // @sace-calls lock
    /// Runs `f` on the live value of `h` mutably; `None` if `h` is not live.
    pub fn with_mut<R>(&self, h: i64, f: impl FnOnce(&mut T) -> R) -> Option<R> {
        self.lock().live.get_mut(&h).map(f)
    }

    // @sace-calls lock
    /// Takes the value of `h` out of the table; `h` is dead from now on, forever.
    pub fn remove(&self, h: i64) -> Option<T> {
        self.lock().live.remove(&h)
    }

    // @sace-calls lock
    /// Takes the value of `h` out of the table only when `pred` holds for it (atomically, under
    /// the table lock); otherwise `None` and `h` stays live.
    pub fn remove_if(&self, h: i64, pred: impl FnOnce(&T) -> bool) -> Option<T> {
        let mut inner = self.lock();
        if inner.live.get(&h).is_some_and(pred) { inner.live.remove(&h) } else { None }
    }

    // @sace-calls lock
    /// The number of live values for which `pred` holds.
    pub fn count_where(&self, pred: impl Fn(&T) -> bool) -> usize {
        self.lock().live.values().filter(|v| pred(v)).count()
    }

    // @sace-calls remove
    /// Removes `h`, returning [`ERR_OK`] if it was live or [`ERR_INVALID_HANDLE`] otherwise.
    pub fn remove_status(&self, h: i64) -> i32 {
        self.remove(h).map_or(ERR_INVALID_HANDLE, |_| ERR_OK)
    }

    // @sace-calls lock
    /// Whether `h` is live.
    pub fn contains(&self, h: i64) -> bool {
        self.lock().live.contains_key(&h)
    }

    // @sace-calls lock
    /// The number of live handles.
    pub fn len(&self) -> usize {
        self.lock().live.len()
    }

    // @sace-calls len
    /// The number of live handles saturated to `i64` (for `*_open_count` exports).
    pub fn live_count(&self) -> i64 {
        i64::try_from(self.len()).unwrap_or(i64::MAX)
    }

    // @sace-calls lock
    /// Whether no handle is live.
    pub fn is_empty(&self) -> bool {
        self.lock().live.is_empty()
    }
}
/// A capped list-builder handle table (`proc` argv lists, `http` header lists, `sqlite` params).
pub struct ListTable<T> {
    table: HandleTable<Vec<T>>,
    cap: usize,
}
