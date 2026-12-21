/// ML-KEM key-generation seed length (`d || z`).
pub const MLKEM_SEED_LEN: usize = 64;
/// ML-KEM encapsulation coins / shared-secret length.
pub const MLKEM_SS_LEN: usize = 32;
/// ML-KEM-768 encapsulation key length.
pub const MLKEM768_EK_LEN: usize = 1184;
/// ML-KEM-768 ciphertext length.
pub const MLKEM768_CT_LEN: usize = 1088;
/// X25519 scalar / point length.
pub const X25519_LEN: usize = 32;
/// ML-DSA key-generation seed length.
pub const MLDSA_SEED_LEN: usize = 32;
/// SLH-DSA-SHA2-128s security parameter `n` (seed / root length).
pub const SLH_N: usize = 16;
/// HKDF salt of the `X25519MLKEM768` combiner.
pub const HYBRID_SALT: &[u8] = b"SAL-X25519MLKEM768-v1";
/// HKDF info of the `X25519MLKEM768` combiner.
pub const HYBRID_INFO: &[u8] = b"sal.stdlib.crypto.kem.x25519mlkem768.shared-secret";
/// Validated ML-KEM encapsulation for either `mlkem768` or `mlkem1024`.
macro_rules! mlkem_encap_arm {
    ($mod:ident, $pk_ty:ident, $public:expr, $coins:expr) => {{
        let pk = $mod::$pk_ty::try_from($public).map_err(|_| ERR_INVALID_KEY)?;
        if !$mod::validate_public_key(&pk) {
            return Err(ERR_INVALID_KEY);
        }
        let (ct, ss) = $mod::encapsulate(&pk, *$coins);
        (ct.as_slice().to_vec(), ss)
    }};
}
/// ML-KEM decapsulation (`MlKemPrivateKey` zeroizes on drop) for either `mlkem768` or `mlkem1024`.
macro_rules! mlkem_decap_arm {
    ($mod:ident, $ct_ty:ident, $seed:expr, $ciphertext:expr) => {{
        let ct = $mod::$ct_ty::try_from($ciphertext).map_err(|_| ERR_INVALID_ARG)?;
        let kp = $mod::generate_key_pair(*$seed);
        $mod::decapsulate(kp.private_key(), &ct)
    }};
}
/// ML-DSA public key derivation for either `ml_dsa_65` or `ml_dsa_87` with key zeroization.
macro_rules! mldsa_pub_arm {
    ($mod:ident, $secret:expr) => {{
        let mut kp = $mod::generate_key_pair(*fixed::<MLDSA_SEED_LEN>($secret, ERR_INVALID_KEY)?);
        kp.signing_key.as_mut_slice().zeroize();
        Ok(kp.verification_key.as_slice().to_vec())
    }};
}
/// ML-DSA hedged signing for either `ml_dsa_65` or `ml_dsa_87` with key zeroization.
macro_rules! mldsa_sign_arm {
    ($mod:ident, $secret:expr, $message:expr, $context:expr, $rnd:expr) => {{
        let mut kp = $mod::generate_key_pair(*fixed::<MLDSA_SEED_LEN>($secret, ERR_INVALID_KEY)?);
        let sig = $mod::sign(&kp.signing_key, $message, $context, *$rnd);
        kp.signing_key.as_mut_slice().zeroize();
        sig.map(|s| s.as_slice().to_vec()).map_err(|_| ERR_INVALID_ARG)
    }};
}
/// ML-DSA signature verification for either `ml_dsa_65` or `ml_dsa_87`.
macro_rules! mldsa_verify_arm {
    ($mod:ident, $vk_ty:ident, $sig_ty:ident, $public:expr, $message:expr, $context:expr, $signature:expr) => {{
        let vk = $mod::$vk_ty::new($public.try_into().map_err(|_| ERR_INVALID_KEY)?);
        let sig = $mod::$sig_ty::new($signature.try_into().map_err(|_| ERR_CRYPTO)?);
        $mod::verify(&vk, $message, $context, &sig).map_err(|_| ERR_CRYPTO)
    }};
}
/// The secret-key length of `alg`.
#[must_use]
pub fn kem_secret_len(alg: Kem) -> usize {
    match alg {
        Kem::MlKem768 | Kem::MlKem1024 => MLKEM_SEED_LEN,
        Kem::X25519MlKem768 => MLKEM_SEED_LEN + X25519_LEN,
    }
}
/// The encapsulation-coins length of `alg`.
#[must_use]
pub fn kem_coins_len(alg: Kem) -> usize {
    match alg {
        Kem::MlKem768 | Kem::MlKem1024 => MLKEM_SS_LEN,
        Kem::X25519MlKem768 => MLKEM_SS_LEN + X25519_LEN,
    }
}
/// The key-generation seed length of `alg`.
#[must_use]
pub fn sig_seed_len(alg: Sig) -> usize {
    match alg {
        Sig::MlDsa65 | Sig::MlDsa87 => MLDSA_SEED_LEN,
        Sig::SlhDsa128s => 3 * SLH_N,
    }
}
/// A fixed-size copy of `bytes` that zeroizes on drop (`err` on a length mismatch).
fn fixed<const N: usize>(bytes: &[u8], err: i32) -> Res<Zeroizing<[u8; N]>> {
    let mut out = Zeroizing::new([0_u8; N]);
    if bytes.len() != N {
        return Err(err);
    }
    out.copy_from_slice(bytes);
    Ok(out)
}
