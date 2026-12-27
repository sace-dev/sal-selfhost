# SAL Distribution Packaging & Cross-Compilation

This directory holds package manifests, cross-compilation bundle tooling, and release signing notes for SAL.

## Layout

- `homebrew/sal.rb` — Homebrew formula for macOS `arm64`, Linux `x86_64`, and Linux `arm64`. Installs `sal`, `sal3`, and `sal-lsp`.
- `winget/sal.yaml` — Windows Package Manager (`winget`) singleton manifest for Windows `x86_64` (`SAL.Compiler`).
- `cross/bundle.sh` — Cross-compilation runtime bundle builder supporting:
  - `x86_64-unknown-linux-gnu`
  - `aarch64-unknown-linux-gnu`
  - `arm64-apple-darwin`
  - `x86_64-pc-windows-msvc`
  - `wasm32-unknown-unknown`

## Cross-Compilation Usage

```bash
# Preview the bundle layout for a target
bash packaging/cross/bundle.sh --target x86_64-pc-windows-msvc --dry-run

# Build a cross-compilation runtime bundle
bash packaging/cross/bundle.sh \
  --target aarch64-unknown-linux-gnu \
  --bin build/sal3 \
  --version 0.1.0 \
  --out dist/cross
```

## Secret-Gated macOS Signing & Notarization

`.github/workflows/release.yml` automatically signs and notarizes macOS `arm64` binaries whenever `APPLE_CERT_P12` is configured in repository secrets:

| Secret | Purpose |
|---|---|
| `APPLE_CERT_P12` | Base64-encoded Developer ID Application `.p12` certificate |
| `APPLE_CERT_PASSWORD` | Password protecting the `.p12` archive |
| `APPLE_SIGNING_IDENTITY` | `Developer ID Application: ...` signing identity |
| `APPLE_NOTARY_KEY` | Base64-encoded App Store Connect API `.p8` key (optional; enables `notarytool`) |
| `APPLE_NOTARY_KEY_ID` | App Store Connect API Key ID |
| `APPLE_NOTARY_ISSUER_ID` | App Store Connect Issuer UUID |

When `APPLE_CERT_P12` is unset, the signing and notarization step is skipped cleanly so ad-hoc and fork releases still succeed without Apple credentials.
