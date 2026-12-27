// Write endpoints: authenticated publish with SHA-256 verification and immutable R2 storage.

import {
  Env,
  MAX_TARBALL_BYTES,
  PACKAGE_SLUG_RE,
  SEMVER_RE,
  SHA256_HEX_RE,
  authenticateBearer,
  jsonResponse,
  parseDependenciesHeader,
  registryOrigin,
  sha256Hex,
} from "./types";

export async function handlePublish(request: Request, env: Env): Promise<Response> {
  const token = await authenticateBearer(request, env);
  if (!token || (token.scope !== "publish" && token.scope !== "admin")) {
    return jsonResponse({ error: "unauthorized: valid Bearer publish token required" }, 401);
  }
  const url = new URL(request.url);
  const name = (url.searchParams.get("name") ?? request.headers.get("x-sal-package") ?? "").trim();
  const version = (url.searchParams.get("version") ?? request.headers.get("x-sal-version") ?? "").trim();
  const declaredSha256 = (url.searchParams.get("sha256") ?? request.headers.get("x-sal-sha256") ?? "")
    .trim().toLowerCase();
  const unsafeAuditDigest = (request.headers.get("x-sal-unsafe-digest") ?? "").trim().toLowerCase();
  const description = (request.headers.get("x-sal-description") ?? "").trim();
  const repositoryUrl = (request.headers.get("x-sal-repository") ?? "").trim();

  if (!PACKAGE_SLUG_RE.test(name) || !SEMVER_RE.test(version) || !SHA256_HEX_RE.test(declaredSha256)) {
    return jsonResponse({ error: "invalid name, SemVer version, or SHA-256 digest" }, 400);
  }
  if (unsafeAuditDigest !== "" && !SHA256_HEX_RE.test(unsafeAuditDigest)) {
    return jsonResponse({ error: "invalid x-sal-unsafe-digest SHA-256 value" }, 400);
  }
  const dependencies = parseDependenciesHeader(request.headers.get("x-sal-dependencies"));
  if (!dependencies) {
    return jsonResponse({ error: "invalid x-sal-dependencies JSON object" }, 400);
  }

  const tarballBuffer = await request.arrayBuffer();
  if (tarballBuffer.byteLength === 0 || tarballBuffer.byteLength > MAX_TARBALL_BYTES) {
    return jsonResponse({ error: "tarball size must be between 1 byte and 32 MiB" }, 413);
  }
  const actualSha256 = await sha256Hex(tarballBuffer);
  if (actualSha256 !== declaredSha256) {
    return jsonResponse(
      { error: "tarball SHA-256 digest mismatch", expected: declaredSha256, actual: actualSha256 },
      400
    );
  }

  const ownerRow = await env.DB.prepare("SELECT owner_handle FROM packages WHERE name = ?1")
    .bind(name).first<{ owner_handle: string }>();
  if (ownerRow && ownerRow.owner_handle !== token.owner_handle && token.scope !== "admin") {
    return jsonResponse({ error: `package ${name} is owned by another publisher` }, 403);
  }
  const existing = await env.DB.prepare(
    "SELECT version FROM versions WHERE package_name = ?1 AND version = ?2"
  ).bind(name, version).first<{ version: string }>();
  if (existing) {
    return jsonResponse({ error: `version ${name}@${version} is immutable and already published` }, 409);
  }

  const tarballKey = `tarballs/${name}/${version}.tar.gz`;
  await env.TARBALLS.put(tarballKey, tarballBuffer, {
    httpMetadata: { contentType: "application/gzip", cacheControl: "public, max-age=31536000, immutable" },
    customMetadata: { name, version, sha256: actualSha256, unsafe_audit_digest: unsafeAuditDigest },
  });

  const now = new Date().toISOString();
  await env.DB.batch([
    env.DB.prepare(
      `INSERT INTO packages (name, description, repository_url, owner_handle, created_at, updated_at)
       VALUES (?1, ?2, ?3, ?4, ?5, ?5)
       ON CONFLICT(name) DO UPDATE SET
         description = CASE WHEN excluded.description != '' THEN excluded.description ELSE packages.description END,
         repository_url = CASE WHEN excluded.repository_url != '' THEN excluded.repository_url ELSE packages.repository_url END,
         updated_at = excluded.updated_at`
    ).bind(name, description, repositoryUrl, token.owner_handle, now),
    env.DB.prepare(
      `INSERT INTO versions
         (package_name, version, sha256, tarball_key, size_bytes, yanked, unsafe_audit_digest, dependencies_json, published_at)
       VALUES (?1, ?2, ?3, ?4, ?5, 0, ?6, ?7, ?8)`
    ).bind(name, version, actualSha256, tarballKey, tarballBuffer.byteLength, unsafeAuditDigest, JSON.stringify(dependencies), now),
  ]);

  const tarballUrl = `${registryOrigin(env)}/tarballs/${name}/${version}.tar.gz`;
  return jsonResponse({ published: true, name, version, sha256: actualSha256, tarball_url: tarballUrl }, 201);
}

export async function handleYank(name: string, version: string, request: Request, env: Env): Promise<Response> {
  const token = await authenticateBearer(request, env);
  if (!token) return jsonResponse({ error: "unauthorized" }, 401);
  const pkg = await env.DB.prepare("SELECT owner_handle FROM packages WHERE name = ?1")
    .bind(name).first<{ owner_handle: string }>();
  if (!pkg) return jsonResponse({ error: "package not found" }, 404);
  if (pkg.owner_handle !== token.owner_handle && token.scope !== "admin") {
    return jsonResponse({ error: "forbidden" }, 403);
  }
  await env.DB.prepare("UPDATE versions SET yanked = 1 WHERE package_name = ?1 AND version = ?2")
    .bind(name, version).run();
  return jsonResponse({ yanked: true, name, version }, 200);
}
