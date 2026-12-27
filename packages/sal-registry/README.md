# SAL Package Registry (`pkg.sal-lang.org`)

Lightweight Cloudflare Workers + R2 + D1 registry for `sal pkg`.

## Storage & Caching

- **R2 (`TARBALLS`)**: Immutable `.tar.gz` tarballs served from Cloudflare CDN edge with `Cache-Control: public, max-age=31536000, immutable` and `X-Content-SHA256`.
- **D1 (`DB`)**: Metadata index (`packages`, `versions`, `tokens`) storing SHA-256 digests, `[unsafe]` capability audit digests, and SHA-256-hashed bearer tokens.
- **Immutability**: `POST /publish` verifies the uploaded tarball SHA-256 before writing to R2 and rejects already-published `(name, version)` pairs with `409 Conflict`.

## HTTP API

| Method | Path | Description |
|---|---|---|
| `GET` | `/health` | Service liveness check |
| `GET` | `/index/:name.json` | Package metadata and version list for SemVer resolution |
| `GET` | `/tarballs/:name/:version.tar.gz` | Immutable `.tar.gz` archive from R2 |
| `POST` | `/publish?name=<name>&version=<ver>&sha256=<hex>` | Authenticated publish (`Authorization: Bearer <token>`) |
| `POST` | `/yank/:name/:version` | Mark a version yanked |

## Deploy

```bash
wrangler d1 create sal-registry-index
wrangler d1 execute sal-registry-index --file=schema.sql
wrangler r2 bucket create sal-registry-tarballs
wrangler deploy
```
