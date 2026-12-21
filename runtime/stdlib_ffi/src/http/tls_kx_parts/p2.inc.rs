impl SupportedKxGroup for X25519MlKem768Group {
    // @sace-calls kx_random
    // @sace-calls kx_x25519_pair
    fn start(&self) -> Result<Box<dyn ActiveKeyExchange>, Error> {
        let mlkem_seed = kx_random::<MLKEM_SEED_LEN>()?;
        let mlkem_pk = provider()
            .kem_public_key(Kem::MlKem768, mlkem_seed.as_slice())
            .map_err(|_| Error::General("ml-kem-768 key generation failed".into()))?;
        let (x25519, x25519_public) = kx_x25519_pair()?;
        let mut share = Vec::with_capacity(HYBRID_CLIENT_SHARE_LEN);
        share.extend_from_slice(&mlkem_pk);
        share.extend_from_slice(&x25519_public);
        Ok(Box::new(ActiveHybrid { mlkem_seed, x25519, share }))
    }

    // @sace-calls kx_invalid_share
    // @sace-calls kx_random
    // @sace-calls kx_x25519_pair
    // @sace-calls kx_x25519_shared
    // @sace-calls kx_hybrid_secret
    fn start_and_complete(&self, client_share: &[u8]) -> Result<CompletedKeyExchange, Error> {
        if client_share.len() != HYBRID_CLIENT_SHARE_LEN {
            return Err(kx_invalid_share());
        }
        let (ek, x25519_peer) = client_share.split_at(pq::MLKEM768_EK_LEN);
        let coins = kx_random::<MLKEM_SS_LEN>()?;
        let (ciphertext, pq_secret) =
            provider().kem_encapsulate(Kem::MlKem768, ek, coins.as_slice()).map_err(|_| kx_invalid_share())?;
        let (x25519, x25519_public) = kx_x25519_pair()?;
        let classical = kx_x25519_shared(&x25519, x25519_peer)?;
        let mut pub_key = Vec::with_capacity(HYBRID_SERVER_SHARE_LEN);
        pub_key.extend_from_slice(&ciphertext);
        pub_key.extend_from_slice(&x25519_public);
        let secret = kx_hybrid_secret(&pq_secret, &classical)?;
        Ok(CompletedKeyExchange { group: NamedGroup::X25519MLKEM768, pub_key, secret })
    }

    fn name(&self) -> NamedGroup {
        NamedGroup::X25519MLKEM768
    }

    fn usable_for_version(&self, version: ProtocolVersion) -> bool {
        version == ProtocolVersion::TLSv1_3
    }
}
/// A started `X25519MLKEM768` exchange (client side); both seeds zeroize on drop.
struct ActiveHybrid {
    mlkem_seed: Zeroizing<[u8; MLKEM_SEED_LEN]>,
    x25519: Zeroizing<[u8; pq::X25519_LEN]>,
    share: Vec<u8>,
}
impl ActiveKeyExchange for ActiveHybrid {
    // @sace-calls kx_invalid_share
    // @sace-calls kx_x25519_shared
    // @sace-calls kx_hybrid_secret
    fn complete(self: Box<Self>, peer_pub_key: &[u8]) -> Result<SharedSecret, Error> {
        if peer_pub_key.len() != HYBRID_SERVER_SHARE_LEN {
            return Err(kx_invalid_share());
        }
        let (ciphertext, x25519_peer) = peer_pub_key.split_at(pq::MLKEM768_CT_LEN);
        let classical = kx_x25519_shared(&self.x25519, x25519_peer)?;
        let pq_secret =
            provider().kem_decapsulate(Kem::MlKem768, self.mlkem_seed.as_slice(), ciphertext).map_err(|_| kx_invalid_share())?;
        kx_hybrid_secret(&pq_secret, &classical)
    }

    fn hybrid_component(&self) -> Option<(NamedGroup, &[u8])> {
        Some((NamedGroup::X25519, self.share.get(pq::MLKEM768_EK_LEN..)?))
    }

    // @sace-calls kx_x25519_shared
    fn complete_hybrid_component(self: Box<Self>, peer_pub_key: &[u8]) -> Result<SharedSecret, Error> {
        let shared = kx_x25519_shared(&self.x25519, peer_pub_key)?;
        Ok(SharedSecret::from(shared.as_slice()))
    }

    fn pub_key(&self) -> &[u8] {
        &self.share
    }

    fn group(&self) -> NamedGroup {
        NamedGroup::X25519MLKEM768
    }
}
