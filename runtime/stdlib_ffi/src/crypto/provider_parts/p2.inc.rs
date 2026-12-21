/// Copies a 32-byte key into a zeroizing array (`ERR_INVALID_KEY` on a length mismatch).
fn aead_key(key: &[u8]) -> Res<Zeroizing<[u8; KEY_LEN]>> {
    let mut out = Zeroizing::new([0_u8; KEY_LEN]);
    if key.len() != KEY_LEN {
        return Err(ERR_INVALID_KEY);
    }
    out.copy_from_slice(key);
    Ok(out)
}
/// Copies a 12-byte nonce (`ERR_INVALID_ARG` on a length mismatch).
fn aead_nonce(nonce: &[u8]) -> Res<[u8; NONCE_LEN]> {
    nonce.try_into().map_err(|_| ERR_INVALID_ARG)
}
/// Seals `buf` in place with an AES-GCM cipher (128 or 256) and returns the detached 16-byte tag.
///
/// # Errors
/// `ERR_INVALID_ARG` / `ERR_CRYPTO` on cipher failure.
pub(crate) fn aead_gcm_seal<C: AeadInOut>(cipher: &C, nonce: &[u8; NONCE_LEN], aad: &[u8], buf: &mut [u8]) -> Res<[u8; TAG_LEN]> {
    let nonce = Nonce::<C>::try_from(&nonce[..]).map_err(|_| ERR_INVALID_ARG)?;
    let tag: Tag<C> = cipher.encrypt_inout_detached(&nonce, aad, buf.into()).map_err(|_| ERR_CRYPTO)?;
    <[u8; TAG_LEN]>::try_from(tag.as_slice()).map_err(|_| ERR_CRYPTO)
}
/// Opens `buf` in place with an AES-GCM cipher (128 or 256) and detached `tag`.
///
/// # Errors
/// `ERR_CRYPTO` on authentication failure.
pub(crate) fn aead_gcm_open<C: AeadInOut>(cipher: &C, nonce: &[u8; NONCE_LEN], aad: &[u8], buf: &mut [u8], tag: &[u8]) -> Res<()> {
    let nonce = Nonce::<C>::try_from(&nonce[..]).map_err(|_| ERR_INVALID_ARG)?;
    let tag = Tag::<C>::try_from(tag).map_err(|_| ERR_CRYPTO)?;
    cipher.decrypt_inout_detached(&nonce, aad, buf.into(), &tag).map_err(|_| ERR_CRYPTO)
}
/// Seals `buf` in place with `libcrux-chacha20poly1305` and returns the detached 16-byte tag.
///
/// # Errors
/// `ERR_CRYPTO` on cipher failure.
pub(crate) fn chacha_seal_detached(key: &[u8; KEY_LEN], nonce: &[u8; NONCE_LEN], aad: &[u8], buf: &mut [u8]) -> Res<[u8; TAG_LEN]> {
    let mut plain = buf.to_vec();
    let mut tag = [0_u8; TAG_LEN];
    let res = libcrux_chacha20poly1305::encrypt_detached(key, &plain, buf, &mut tag, aad, nonce).map(|_| ()).map_err(|_| ERR_CRYPTO);
    plain.zeroize();
    res.map(|()| tag)
}
/// Opens `buf` in place with `libcrux-chacha20poly1305` and detached `tag`.
///
/// # Errors
/// `ERR_CRYPTO` on authentication failure.
pub(crate) fn chacha_open_detached(key: &[u8; KEY_LEN], nonce: &[u8; NONCE_LEN], aad: &[u8], buf: &mut [u8], tag: &[u8]) -> Res<()> {
    let tag = <&[u8; TAG_LEN]>::try_from(tag).map_err(|_| ERR_CRYPTO)?;
    let sealed = buf.to_vec();
    libcrux_chacha20poly1305::decrypt_detached(key, buf, &sealed, tag, aad, nonce).map(|_| ()).map_err(|_| ERR_CRYPTO)
}
// @sace-calls aead_key
// @sace-calls aead_nonce
// @sace-calls aead_gcm_seal
// @sace-calls chacha_seal_detached
/// `ciphertext || tag` for `alg`.
fn seal_with(alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], plaintext: &[u8]) -> Res<Vec<u8>> {
    let key = aead_key(key)?;
    let nonce = aead_nonce(nonce)?;
    let mut out = Vec::with_capacity(plaintext.len() + TAG_LEN);
    out.extend_from_slice(plaintext);
    let tag = match alg {
        Aead::ChaCha20Poly1305 => chacha_seal_detached(&key, &nonce, aad, &mut out)?,
        Aead::Aes256Gcm => {
            let cipher = Aes256Gcm::new_from_slice(key.as_slice()).map_err(|_| ERR_INVALID_KEY)?;
            aead_gcm_seal(&cipher, &nonce, aad, &mut out)?
        }
    };
    out.extend_from_slice(&tag);
    Ok(out)
}
// @sace-calls aead_key
// @sace-calls aead_nonce
// @sace-calls aead_gcm_open
// @sace-calls chacha_open_detached
/// The plaintext of `sealed` (`ciphertext || tag`); `ERR_CRYPTO` on any authentication failure.
fn open_with(alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], sealed: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    let key = aead_key(key)?;
    let nonce = aead_nonce(nonce)?;
    let body_len = sealed.len().checked_sub(TAG_LEN).ok_or(ERR_CRYPTO)?;
    let (body, tag) = sealed.split_at(body_len);
    let mut out = Zeroizing::new(body.to_vec());
    match alg {
        Aead::ChaCha20Poly1305 => chacha_open_detached(&key, &nonce, aad, &mut out, tag)?,
        Aead::Aes256Gcm => {
            let cipher = Aes256Gcm::new_from_slice(key.as_slice()).map_err(|_| ERR_INVALID_KEY)?;
            aead_gcm_open(&cipher, &nonce, aad, &mut out, tag)?;
        }
    }
    Ok(out)
}
