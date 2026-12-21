// @sace-calls fixed
/// The ML-KEM public key for seed `seed` (768 unless `large`; private key zeroizes on drop).
fn mlkem_public(large: bool, seed: &[u8]) -> Res<Vec<u8>> {
    let seed = fixed::<MLKEM_SEED_LEN>(seed, ERR_INVALID_KEY)?;
    Ok(if large { mlkem1024::generate_key_pair(*seed).pk().to_vec() } else { mlkem768::generate_key_pair(*seed).pk().to_vec() })
}
// @sace-calls fixed
/// ML-KEM encapsulation to a validated public key: `(ciphertext, shared secret)`.
fn mlkem_encapsulate(large: bool, public: &[u8], coins: &[u8]) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)> {
    let coins = fixed::<MLKEM_SS_LEN>(coins, ERR_INVALID_ARG)?;
    let (ct, mut ss) = if large {
        mlkem_encap_arm!(mlkem1024, MlKem1024PublicKey, public, coins)
    } else {
        mlkem_encap_arm!(mlkem768, MlKem768PublicKey, public, coins)
    };
    let shared = Zeroizing::new(ss.to_vec());
    ss.zeroize();
    Ok((ct, shared))
}
// @sace-calls fixed
/// ML-KEM decapsulation with the key re-derived from `seed`.
fn mlkem_decapsulate(large: bool, seed: &[u8], ciphertext: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    let seed = fixed::<MLKEM_SEED_LEN>(seed, ERR_INVALID_KEY)?;
    let mut ss = if large {
        mlkem_decap_arm!(mlkem1024, MlKem1024Ciphertext, seed, ciphertext)
    } else {
        mlkem_decap_arm!(mlkem768, MlKem768Ciphertext, seed, ciphertext)
    };
    let shared = Zeroizing::new(ss.to_vec());
    ss.zeroize();
    Ok(shared)
}
/// The `X25519MLKEM768` combiner.
fn hybrid_combine(kem_shared: &[u8], dh_shared: &[u8; X25519_LEN], ephemeral: &[u8], recipient: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    let mut ikm = Zeroizing::new(Vec::with_capacity(kem_shared.len() + 3 * X25519_LEN));
    ikm.extend_from_slice(kem_shared);
    ikm.extend_from_slice(dh_shared);
    ikm.extend_from_slice(ephemeral);
    ikm.extend_from_slice(recipient);
    let mut out = Zeroizing::new(vec![0_u8; MLKEM_SS_LEN]);
    provider().hkdf_sha256(HYBRID_SALT, &ikm, HYBRID_INFO, &mut out)?;
    Ok(out)
}
// @sace-calls mlkem_encapsulate
// @sace-calls pq_x25519_public
// @sace-calls pq_x25519_shared
// @sace-calls hybrid_combine
/// `X25519MLKEM768` encapsulation: coins are ML-KEM `m` then the ephemeral X25519 scalar.
fn hybrid_encapsulate(public: &[u8], coins: &[u8]) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)> {
    let split = public.len().checked_sub(X25519_LEN).ok_or(ERR_INVALID_KEY)?;
    let (kem_pk, recipient) = public.split_at(split);
    if coins.len() != MLKEM_SS_LEN + X25519_LEN {
        return Err(ERR_INVALID_ARG);
    }
    let (m, eph) = coins.split_at(MLKEM_SS_LEN);
    let (mut ct, kem_shared) = mlkem_encapsulate(false, kem_pk, m)?;
    let ephemeral = pq_x25519_public(eph)?;
    let dh_shared = pq_x25519_shared(eph, recipient)?;
    let ss = hybrid_combine(&kem_shared, &dh_shared, &ephemeral, recipient)?;
    ct.extend_from_slice(&ephemeral);
    Ok((ct, ss))
}
// @sace-calls mlkem_decapsulate
// @sace-calls pq_x25519_public
// @sace-calls pq_x25519_shared
// @sace-calls hybrid_combine
/// `X25519MLKEM768` decapsulation.
fn hybrid_decapsulate(secret: &[u8], ciphertext: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    if secret.len() != MLKEM_SEED_LEN + X25519_LEN {
        return Err(ERR_INVALID_KEY);
    }
    let (seed, scalar) = secret.split_at(MLKEM_SEED_LEN);
    let split = ciphertext.len().checked_sub(X25519_LEN).ok_or(ERR_INVALID_ARG)?;
    let (kem_ct, ephemeral) = ciphertext.split_at(split);
    let kem_shared = mlkem_decapsulate(false, seed, kem_ct)?;
    let dh_shared = pq_x25519_shared(scalar, ephemeral)?;
    let recipient = pq_x25519_public(scalar)?;
    hybrid_combine(&kem_shared, &dh_shared, ephemeral, &recipient)
}
// @sace-calls mlkem_public
// @sace-calls pq_x25519_public
/// The public key of KEM secret key `secret`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a secret key of the wrong length.
pub fn pq_kem_public(alg: Kem, secret: &[u8]) -> Res<Vec<u8>> {
    match alg {
        Kem::MlKem768 => mlkem_public(false, secret),
        Kem::MlKem1024 => mlkem_public(true, secret),
        Kem::X25519MlKem768 => {
            if secret.len() != MLKEM_SEED_LEN + X25519_LEN {
                return Err(ERR_INVALID_KEY);
            }
            let (seed, scalar) = secret.split_at(MLKEM_SEED_LEN);
            let mut pk = mlkem_public(false, seed)?;
            pk.extend_from_slice(&pq_x25519_public(scalar)?);
            Ok(pk)
        }
    }
}
