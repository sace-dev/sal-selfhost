impl<T> ListTable<T> {
    /// An empty list table whose lists hold at most `cap` items.
    #[must_use]
    pub const fn new(cap: usize) -> Self {
        Self { table: HandleTable::new(), cap }
    }

    /// Allocates a new empty list (`0` on handle exhaustion).
    pub fn create(&self) -> i64 {
        self.table.insert(Vec::new())
    }

    /// Appends `item` to list `h` (`ERR_LIMIT` at cap, `ERR_INVALID_HANDLE` for unknown `h`).
    pub fn push(&self, h: i64, item: T) -> i32 {
        self.table
            .with_mut(h, |list| {
                if list.len() >= self.cap {
                    return ERR_LIMIT;
                }
                list.push(item);
                ERR_OK
            })
            .unwrap_or(ERR_INVALID_HANDLE)
    }

    /// Frees list `h` (`ERR_INVALID_HANDLE` if not live).
    pub fn free(&self, h: i64) -> i32 {
        self.table.remove_status(h)
    }

    /// The number of live list handles.
    pub fn live_count(&self) -> i64 {
        self.table.live_count()
    }
}
impl<T: Clone> ListTable<T> {
    /// A clone of list `h` (`0` means the empty list).
    ///
    /// # Errors
    /// [`ERR_INVALID_HANDLE`] for a non-zero handle that is not live.
    pub fn snapshot(&self, h: i64) -> Result<Vec<T>, i32> {
        if h == 0 {
            return Ok(Vec::new());
        }
        self.table.with(h, Clone::clone).ok_or(ERR_INVALID_HANDLE)
    }
}
