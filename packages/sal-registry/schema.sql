-- D1 schema for the SAL Package Registry (pkg.sal-lang.org).
-- Immutable content-addressed tarballs live in R2; metadata and auth tokens live here.

CREATE TABLE IF NOT EXISTS packages (
  name TEXT PRIMARY KEY,
  description TEXT NOT NULL DEFAULT '',
  repository_url TEXT NOT NULL DEFAULT '',
  owner_handle TEXT NOT NULL,
  created_at TEXT NOT NULL,
  updated_at TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS versions (
  package_name TEXT NOT NULL,
  version TEXT NOT NULL,
  sha256 TEXT NOT NULL,
  tarball_key TEXT NOT NULL,
  size_bytes INTEGER NOT NULL,
  yanked INTEGER NOT NULL DEFAULT 0,
  unsafe_audit_digest TEXT NOT NULL DEFAULT '',
  dependencies_json TEXT NOT NULL DEFAULT '{}',
  published_at TEXT NOT NULL,
  PRIMARY KEY (package_name, version),
  FOREIGN KEY (package_name) REFERENCES packages(name) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_versions_package_published
  ON versions (package_name, published_at DESC);

CREATE INDEX IF NOT EXISTS idx_versions_sha256
  ON versions (sha256);

CREATE TABLE IF NOT EXISTS tokens (
  token_hash TEXT PRIMARY KEY,
  owner_handle TEXT NOT NULL,
  scope TEXT NOT NULL DEFAULT 'publish',
  label TEXT NOT NULL DEFAULT '',
  created_at TEXT NOT NULL,
  revoked_at TEXT
);

CREATE INDEX IF NOT EXISTS idx_tokens_owner
  ON tokens (owner_handle);
