/// `X25519MLKEM768` client key share length (1216).
pub const HYBRID_CLIENT_SHARE_LEN: usize = pq::MLKEM768_EK_LEN + pq::X25519_LEN;
/// `X25519MLKEM768` server key share length (1120).
pub const HYBRID_SERVER_SHARE_LEN: usize = pq::MLKEM768_CT_LEN + pq::X25519_LEN;
/// `X25519MLKEM768` shared secret length (64).
pub const HYBRID_SECRET_LEN: usize = MLKEM_SS_LEN + pq::X25519_LEN;
/// The post-quantum hybrid group, offered first (and alone under `PostQuantumStrict`).
pub static X25519MLKEM768: &dyn SupportedKxGroup = &X25519MlKem768Group;
/// The classical group, only for `HybridPreferred` fallback and classical-only test servers.
pub static X25519: &dyn SupportedKxGroup = &X25519Group;
/// X25519 as `PostQuantumStrict` clients name it: a server that asks for it learns that they refuse.
pub static REFUSED_X25519: &dyn SupportedKxGroup = &RefusedX25519Group;
/// A malformed peer key share.
fn kx_invalid_share() -> Error {
    Error::PeerMisbehaved(PeerMisbehaved::InvalidKeyShare)
}
/// `N` secret bytes from [`CryptoProvider::fill_random`], zeroized on drop.
fn kx_random<const N: usize>() -> Result<Zeroizing<[u8; N]>, Error> {
    let mut buf = Zeroizing::new([0_u8; N]);
    provider().fill_random(buf.as_mut()).map_err(|_| Error::FailedToGetRandomBytes)?;
    Ok(buf)
}
// @sace-calls kx_random
/// A fresh X25519 key pair: the zeroizing private scalar and its public key.
fn kx_x25519_pair() -> Result<(Zeroizing<[u8; pq::X25519_LEN]>, [u8; pq::X25519_LEN]), Error> {
    let secret = kx_random::<{ pq::X25519_LEN }>()?;
    let public = provider().x25519_public(secret.as_slice()).map_err(|_| Error::General("x25519 key generation failed".into()))?;
    Ok((secret, public))
}
// @sace-calls kx_invalid_share
/// The X25519 shared secret via [`CryptoProvider::x25519_shared`] (rejects low-order points).
fn kx_x25519_shared(secret: &[u8; pq::X25519_LEN], peer: &[u8]) -> Result<Zeroizing<[u8; pq::X25519_LEN]>, Error> {
    provider().x25519_shared(secret, peer).map_err(|_| kx_invalid_share())
}
/// `pq || classical` (64 bytes, RFC draft TLS layout) as a [`SharedSecret`].
fn kx_hybrid_secret(pq: &[u8], classical: &[u8; pq::X25519_LEN]) -> Result<SharedSecret, Error> {
    if pq.len() != MLKEM_SS_LEN {
        return Err(Error::General("unexpected ML-KEM shared secret length".into()));
    }
    let mut both = [0_u8; HYBRID_SECRET_LEN];
    let (head, tail) = both.split_at_mut(MLKEM_SS_LEN);
    head.copy_from_slice(pq);
    tail.copy_from_slice(classical);
    let secret = SharedSecret::from(&both[..]);
    both.zeroize();
    Ok(secret)
}
/// Classical X25519 (RFC 7748 / RFC 8446).
#[derive(Debug)]
pub struct X25519Group;
impl SupportedKxGroup for X25519Group {
    // @sace-calls kx_x25519_pair
    fn start(&self) -> Result<Box<dyn ActiveKeyExchange>, Error> {
        let (secret, public) = kx_x25519_pair()?;
        Ok(Box::new(ActiveX25519 { secret, public }))
    }

    fn name(&self) -> NamedGroup {
        NamedGroup::X25519
    }
}
/// A started X25519 exchange.
struct ActiveX25519 {
    secret: Zeroizing<[u8; pq::X25519_LEN]>,
    public: [u8; pq::X25519_LEN],
}
impl ActiveKeyExchange for ActiveX25519 {
    // @sace-calls kx_x25519_shared
    fn complete(self: Box<Self>, peer_pub_key: &[u8]) -> Result<SharedSecret, Error> {
        let shared = kx_x25519_shared(&self.secret, peer_pub_key)?;
        Ok(SharedSecret::from(shared.as_slice()))
    }

    fn pub_key(&self) -> &[u8] {
        &self.public
    }

    fn group(&self) -> NamedGroup {
        NamedGroup::X25519
    }
}
/// X25519 that never starts. A server without post-quantum key exchange has to ask for a group that the
/// client names, so this tells it apart from one that fails for another reason.
#[derive(Debug)]
struct RefusedX25519Group;
impl SupportedKxGroup for RefusedX25519Group {
    fn start(&self) -> Result<Box<dyn ActiveKeyExchange>, Error> {
        Err(Error::PeerIncompatible(PeerIncompatible::NoKxGroupsInCommon))
    }

    fn name(&self) -> NamedGroup {
        NamedGroup::X25519
    }
}
/// The `X25519MLKEM768` hybrid group.
#[derive(Debug)]
pub struct X25519MlKem768Group;
