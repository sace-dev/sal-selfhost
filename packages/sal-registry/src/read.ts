// Read endpoints: package metadata index from D1 and immutable tarballs from R2 CDN edge.

import {
  Env,
  PACKAGE_SLUG_RE,
  PackageRow,
  SEMVER_RE,
  VersionRow,
  jsonResponse,
  registryOrigin,
} from "./types";

export async function handleGetIndex(name: string, env: Env): Promise<Response> {
  if (!PACKAGE_SLUG_RE.test(name)) {
    return jsonResponse({ error: "invalid package name" }, 400);
  }
  const pkg = await env.DB.prepare(
    "SELECT name, description, repository_url, owner_handle FROM packages WHERE name = ?1"
  )
    .bind(name)
    .first<PackageRow>();
  if (!pkg) {
    return jsonResponse({ error: `package not found: ${name}` }, 404);
  }
  const rows = await env.DB.prepare(
    `SELECT package_name, version, sha256, tarball_key, size_bytes, yanked,
            unsafe_audit_digest, dependencies_json, published_at
       FROM versions
      WHERE package_name = ?1
      ORDER BY published_at ASC, version ASC`
  )
    .bind(name)
    .all<VersionRow>();

  const origin = registryOrigin(env);
  const versions = (rows.results ?? []).map((row) => ({
    version: row.version,
    sha256: row.sha256,
    yanked: row.yanked !== 0,
    tarball_url: `${origin}/tarballs/${pkg.name}/${row.version}.tar.gz`,
    size_bytes: row.size_bytes,
    unsafe_audit_digest: row.unsafe_audit_digest,
    dependencies: JSON.parse(row.dependencies_json || "{}") as Record<string, string>,
    published_at: row.published_at,
  }));

  return jsonResponse(
    { name: pkg.name, description: pkg.description, repository_url: pkg.repository_url, versions },
    200,
    { "cache-control": "public, max-age=60, stale-while-revalidate=300" }
  );
}

export async function handleGetTarball(name: string, version: string, env: Env): Promise<Response> {
  if (!PACKAGE_SLUG_RE.test(name) || !SEMVER_RE.test(version)) {
    return jsonResponse({ error: "invalid package coordinate" }, 400);
  }
  const object = await env.TARBALLS.get(`tarballs/${name}/${version}.tar.gz`);
  if (!object) {
    return jsonResponse({ error: `tarball not found: ${name}@${version}` }, 404);
  }
  const digest = object.customMetadata?.sha256 ?? "";
  const headers = new Headers();
  headers.set("content-type", "application/gzip");
  headers.set("cache-control", "public, max-age=31536000, immutable");
  if (digest) {
    headers.set("etag", `"${digest}"`);
    headers.set("x-content-sha256", digest);
  }
  return new Response(object.body, { status: 200, headers });
}
