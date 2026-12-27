// Shared types, validation, and crypto helpers for the SAL package registry worker.

export interface Env {
  TARBALLS: R2Bucket;
  DB: D1Database;
  REGISTRY_ORIGIN?: string;
}

export interface PackageRow {
  name: string;
  description: string;
  repository_url: string;
  owner_handle: string;
}

export interface VersionRow {
  package_name: string;
  version: string;
  sha256: string;
  tarball_key: string;
  size_bytes: number;
  yanked: number;
  unsafe_audit_digest: string;
  dependencies_json: string;
  published_at: string;
}

export interface TokenRow {
  owner_handle: string;
  scope: string;
}

export const MAX_TARBALL_BYTES = 32 * 1024 * 1024;
export const PACKAGE_SLUG_RE = /^[a-z][a-z0-9_-]{0,63}$/;
export const SEMVER_RE = /^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?(?:\+([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?$/;
export const SHA256_HEX_RE = /^[a-f0-9]{64}$/;

export function registryOrigin(env: Env): string {
  return (env.REGISTRY_ORIGIN ?? "https://pkg.sal-lang.org").replace(/\/+$/, "");
}

export function jsonResponse(
  payload: unknown,
  status = 200,
  extraHeaders: Record<string, string> = {}
): Response {
  return new Response(JSON.stringify(payload), {
    status,
    headers: { "content-type": "application/json; charset=utf-8", ...extraHeaders },
  });
}

export async function sha256Hex(buffer: ArrayBuffer): Promise<string> {
  const digest = await crypto.subtle.digest("SHA-256", buffer);
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

export async function authenticateBearer(request: Request, env: Env): Promise<TokenRow | null> {
  const header = request.headers.get("authorization") ?? "";
  if (!header.startsWith("Bearer ")) return null;
  const rawToken = header.slice(7).trim();
  if (!rawToken) return null;
  const tokenHash = await sha256Hex(new TextEncoder().encode(rawToken).buffer);
  const row = await env.DB.prepare(
    "SELECT owner_handle, scope FROM tokens WHERE token_hash = ?1 AND revoked_at IS NULL"
  )
    .bind(tokenHash)
    .first<TokenRow>();
  return row ?? null;
}

export function parseDependenciesHeader(rawHeader: string | null): Record<string, string> | null {
  if (!rawHeader || rawHeader.trim() === "") return {};
  try {
    const parsed = JSON.parse(rawHeader) as unknown;
    if (!parsed || typeof parsed !== "object" || Array.isArray(parsed)) return null;
    const clean: Record<string, string> = {};
    for (const [key, value] of Object.entries(parsed as Record<string, unknown>)) {
      if (!PACKAGE_SLUG_RE.test(key) || typeof value !== "string") return null;
      clean[key] = value;
    }
    return clean;
  } catch {
    return null;
  }
}
