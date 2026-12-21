impl KeyRingState {
    /// A ring whose key `1` is `first` (active).
    #[must_use]
    pub fn new(policy: Policy, aead: Aead, first: Zeroizing<Vec<u8>>) -> Self {
        let mut keys = BTreeMap::new();
        keys.insert(1, RingKey { status: KeyStatus::Active, key: first });
        Self { policy, aead, keys, active: Some(1) }
    }

    /// The ring's policy.
    #[must_use]
    pub fn policy(&self) -> Policy {
        self.policy
    }

    /// The id of the active key.
    ///
    /// # Errors
    ///
    /// [`ERR_NO_KEY`] when no key is active.
    pub fn active_id(&self) -> Res<u64> {
        self.active.ok_or(ERR_NO_KEY)
    }

    /// The status of key `id`, if the ring ever had it.
    #[must_use]
    pub fn status_of(&self, id: u64) -> Option<KeyStatus> {
        self.keys.get(&id).map(|k| k.status)
    }

    /// Atomically retires the active key and activates `key` as `max id + 1`.
    ///
    /// # Errors
    ///
    /// `ERR_LIMIT` once key ids are exhausted.
    pub fn rotate(&mut self, key: Zeroizing<Vec<u8>>) -> Res<u64> {
        let id = self.keys.keys().next_back().copied().unwrap_or(0).checked_add(1).ok_or(ERR_LIMIT)?;
        if let Some(old) = self.active.and_then(|a| self.keys.get_mut(&a)) {
            old.status = KeyStatus::Retired;
        }
        self.keys.insert(id, RingKey { status: KeyStatus::Active, key });
        self.active = Some(id);
        Ok(id)
    }

    /// Retires key `id` (open-only from now on).
    ///
    /// # Errors
    ///
    /// [`ERR_NO_KEY`] for an unknown id, [`ERR_POLICY`] for a revoked key.
    pub fn retire(&mut self, id: u64) -> Res<()> {
        let entry = self.keys.get_mut(&id).ok_or(ERR_NO_KEY)?;
        if entry.status == KeyStatus::Revoked {
            return Err(ERR_POLICY);
        }
        entry.status = KeyStatus::Retired;
        if self.active == Some(id) {
            self.active = None;
        }
        Ok(())
    }

    /// Revokes key `id`: zeroizes its bytes; it neither seals nor opens again. Idempotent.
    ///
    /// # Errors
    ///
    /// [`ERR_NO_KEY`] for an unknown id.
    pub fn revoke(&mut self, id: u64) -> Res<()> {
        let entry = self.keys.get_mut(&id).ok_or(ERR_NO_KEY)?;
        entry.key.zeroize();
        entry.status = KeyStatus::Revoked;
        if self.active == Some(id) {
            self.active = None;
        }
        Ok(())
    }

    // @sace-calls active_id
    // @sace-calls sealed_aad
    // @sace-calls encode_sealed
    // @sace-calls aead_seal
    /// Seals `plaintext` under the active key and `nonce`; returns the wire form.
    ///
    /// # Errors
    ///
    /// [`ERR_NO_KEY`] without an active key, provider errors otherwise.
    pub fn seal_active(&self, nonce: [u8; NONCE_LEN], plaintext: &[u8], context: &[u8]) -> Res<Vec<u8>> {
        let key_id = self.active_id()?;
        let entry = self.keys.get(&key_id).ok_or(ERR_NO_KEY)?;
        let alg_id = u32::try_from(self.aead.alg_id()).map_err(|_| ERR_POLICY)?;
        let aad = sealed_aad(ENVELOPE_VERSION, alg_id, key_id, context);
        let ciphertext = provider().aead_seal(self.aead, &entry.key, &nonce, &aad, plaintext)?;
        Ok(encode_sealed(&SealedParts { version: ENVELOPE_VERSION, alg_id, key_id, nonce, ciphertext }))
    }

    // @sace-calls check_version
    // @sace-calls sealed_aad
    // @sace-calls aead_open
    /// Opens an envelope sealed by this ring. Fails closed: an unknown version or algorithm and a
    /// revoked key are [`ERR_POLICY`], an unknown key id [`ERR_NO_KEY`], tampering `ERR_CRYPTO`.
    ///
    /// # Errors
    ///
    /// See above.
    pub fn open_sealed(&self, parts: &SealedParts, context: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
        check_version(parts.version)?;
        if i64::from(parts.alg_id) != self.aead.alg_id() {
            return Err(ERR_POLICY);
        }
        let entry = self.keys.get(&parts.key_id).ok_or(ERR_NO_KEY)?;
        if entry.status == KeyStatus::Revoked {
            return Err(ERR_POLICY);
        }
        let aad = sealed_aad(parts.version, parts.alg_id, parts.key_id, context);
        provider().aead_open(self.aead, &entry.key, &parts.nonce, &aad, &parts.ciphertext)
    }
}
