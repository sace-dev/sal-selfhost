// Cloudflare Workers + R2 + D1 entrypoint for pkg.sal-lang.org.

import { handlePublish, handleYank } from "./publish";
import { handleGetIndex, handleGetTarball } from "./read";
import { Env, jsonResponse } from "./types";

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    const { pathname } = new URL(request.url);
    if (request.method === "GET" && pathname === "/health") {
      return jsonResponse({ ok: true, service: "sal-registry" });
    }
    if (request.method === "GET" && pathname.startsWith("/index/") && pathname.endsWith(".json")) {
      return handleGetIndex(pathname.slice("/index/".length, -".json".length), env);
    }
    if (request.method === "GET" && pathname.startsWith("/tarballs/") && pathname.endsWith(".tar.gz")) {
      const remainder = pathname.slice("/tarballs/".length, -".tar.gz".length);
      const slash = remainder.indexOf("/");
      if (slash > 0 && slash === remainder.lastIndexOf("/")) {
        return handleGetTarball(remainder.slice(0, slash), remainder.slice(slash + 1), env);
      }
      return jsonResponse({ error: "invalid tarball path" }, 400);
    }
    if (request.method === "POST" && pathname === "/publish") {
      return handlePublish(request, env);
    }
    if (request.method === "POST" && pathname.startsWith("/yank/")) {
      const parts = pathname.slice("/yank/".length).split("/");
      if (parts.length === 2) {
        return handleYank(parts[0], parts[1], request, env);
      }
    }
    return jsonResponse({ error: "not found" }, 404);
  },
};
