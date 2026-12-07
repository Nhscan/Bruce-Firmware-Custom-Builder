/**
 * Bruce custom firmware builder - Cloudflare Worker API.
 *
 * Security model
 * --------------
 * - This Worker is the only component that holds GITHUB_TOKEN. The browser
 *   never sees the token; it only receives JSON and a proxied artifact ZIP.
 * - Build inputs are allowlisted: board IDs come from boards.json, app IDs
 *   come from apps.json, and branches are limited to main/bruce-rf-custom. There is no
 *   pass-through for build flags, refs, scripts, or URLs.
 * - KV quotas are a best-effort abuse control. KV is eventually consistent,
 *   so concurrent requests can briefly overshoot the limit. Use Turnstile
 *   (TURNSTILE_SECRET) and, if needed, GitHub environment protection rules
 *   for a hard guarantee.
 * - Locked catalog apps are added server-side, so clients cannot accidentally
 *   disable core functionality. Dependencies are checked before dispatch.
 */

// Bundled at deploy time so the API always matches the manifests committed
// alongside it. raw.githubusercontent.com can serve a stale branch copy for
// minutes after a push, which made the Worker validate against an old catalog.
import APPS_MANIFEST from "../../apps.json";
import BOARDS_MANIFEST from "../../boards.json";

const GITHUB_API = "https://api.github.com";
const GITHUB_API_VERSION = "2022-11-28";
const WORKFLOW_PATH = ".github/workflows/custom-builder.yml";
// The Actions dispatch endpoint accepts the workflow file name (basename).
const WORKFLOW_FILE = WORKFLOW_PATH.split("/").pop();

const DEFAULT_BOARDS_URL =
  "https://raw.githubusercontent.com/Nhscan/Bruce-Firmware-Custom-Builder/main/builder/boards.json";
const DEFAULT_APPS_URL =
  "https://raw.githubusercontent.com/Nhscan/Bruce-Firmware-Custom-Builder/main/builder/apps.json";

const ALLOWED_BRANCHES = Object.freeze(["main", "bruce-rf-custom"]);

const MAX_BODY_BYTES = 8 * 1024;
const MAX_MANIFEST_BYTES = 2 * 1024 * 1024;
const MAX_APPS_PER_REQUEST = 100;
const MAX_TURNSTILE_TOKEN_LENGTH = 4096;
const MANIFEST_TTL_MS = 60 * 60 * 1000; // ~1 hour, per Worker isolate

const QUOTA_PER_IP = 3;
const QUOTA_GLOBAL = 100;
const QUOTA_TTL_SECONDS = 2 * 24 * 60 * 60; // ~2 days

const TURNSTILE_VERIFY_URL =
  "https://challenges.cloudflare.com/turnstile/v0/siteverify";

const BOARD_RE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
const APP_ID_RE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;
const REPO_RE = /^[A-Za-z0-9_.-]+\/[A-Za-z0-9_.-]+$/;
const RUN_ID_RE = /^\d{1,20}$/;

const BUILD_KEYS = new Set([
  "board",
  "apps",
  "branch",
  "turnstileToken",
  "allowOversize",
]);

class ApiError extends Error {
  constructor(status, code, message, { headers = {}, details = {} } = {}) {
    super(message);
    this.name = "ApiError";
    this.status = status;
    this.code = code;
    this.headers = headers;
    this.details = details;
  }
}

/* -------------------------------------------------------------------------- */
/* HTTP helpers                                                               */
/* -------------------------------------------------------------------------- */

function allowedOrigin(env) {
  const configured =
    typeof env.ALLOWED_ORIGIN === "string" ? env.ALLOWED_ORIGIN.trim() : "";
  if (!configured) return "*";
  // Accept "https://example.com/" but emit the canonical origin form.
  return configured.replace(/\/+$/, "") || "*";
}

function corsHeaders(env) {
  return {
    "Access-Control-Allow-Origin": allowedOrigin(env),
    "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type, X-Builder-Key",
    "Access-Control-Max-Age": "86400",
    Vary: "Origin",
  };
}

function jsonResponse(env, body, status = 200, extraHeaders = {}) {
  const headers = new Headers(corsHeaders(env));
  headers.set("Content-Type", "application/json; charset=utf-8");
  headers.set("Cache-Control", "no-store");
  headers.set("X-Content-Type-Options", "nosniff");
  for (const [key, value] of Object.entries(extraHeaders || {})) {
    headers.set(key, String(value));
  }
  return new Response(JSON.stringify(body), { status, headers });
}

function errorResponse(env, status, code, message, { headers = {}, details = {} } = {}) {
  return jsonResponse(
    env,
    { ok: false, error: code, message, ...details },
    status,
    headers,
  );
}

function assertMethod(method, allowed) {
  if (!allowed.includes(method)) {
    throw new ApiError(405, "method_not_allowed", `Use ${allowed.join(" or ")}.`, {
      headers: { Allow: allowed.join(", ") },
    });
  }
}

function normalizePath(pathname) {
  const trimmed = pathname.replace(/\/+$/, "");
  return trimmed || "/";
}

function secondsUntilUtcMidnight(now = new Date()) {
  const nextMidnight = Date.UTC(
    now.getUTCFullYear(),
    now.getUTCMonth(),
    now.getUTCDate() + 1,
  );
  return Math.max(1, Math.ceil((nextMidnight - now.getTime()) / 1000));
}

/* -------------------------------------------------------------------------- */
/* Request validation                                                         */
/* -------------------------------------------------------------------------- */

async function readTextWithLimit(request, maxBytes) {
  if (!request.body) return "";

  const reader = request.body.getReader();
  const chunks = [];
  let total = 0;

  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      if (!value) continue;

      total += value.byteLength;
      if (total > maxBytes) {
        try {
          await reader.cancel();
        } catch {
          // The stream may already be closed; the size check still stands.
        }
        throw new ApiError(
          413,
          "payload_too_large",
          `Request body must be at most ${maxBytes} bytes.`,
        );
      }
      chunks.push(value);
    }
  } finally {
    try {
      reader.releaseLock();
    } catch {
      // Ignore release errors after cancellation.
    }
  }

  if (total === 0) return "";

  const bytes = new Uint8Array(total);
  let offset = 0;
  for (const chunk of chunks) {
    bytes.set(chunk, offset);
    offset += chunk.byteLength;
  }
  return new TextDecoder().decode(bytes);
}

async function readJsonObject(request, allowedKeys = BUILD_KEYS) {
  const contentType = (request.headers.get("Content-Type") || "")
    .split(";")[0]
    .trim()
    .toLowerCase();

  if (contentType !== "application/json" && !contentType.endsWith("+json")) {
    throw new ApiError(
      415,
      "unsupported_media_type",
      "Content-Type must be application/json.",
    );
  }

  const declaredLength = request.headers.get("Content-Length");
  if (declaredLength !== null) {
    const declared = Number(declaredLength);
    if (!Number.isInteger(declared) || declared < 0) {
      throw new ApiError(400, "invalid_content_length", "Invalid Content-Length header.");
    }
    if (declared > MAX_BODY_BYTES) {
      throw new ApiError(
        413,
        "payload_too_large",
        `Request body must be at most ${MAX_BODY_BYTES} bytes.`,
      );
    }
  }

  const text = await readTextWithLimit(request, MAX_BODY_BYTES);
  if (!text.trim()) {
    throw new ApiError(400, "invalid_json", "Request body must be a JSON object.");
  }

  let body;
  try {
    body = JSON.parse(text);
  } catch {
    throw new ApiError(400, "invalid_json", "Request body is not valid JSON.");
  }

  if (!isPlainObject(body)) {
    throw new ApiError(400, "invalid_body", "Request body must be a JSON object.");
  }

  for (const key of Object.keys(body)) {
    if (!allowedKeys.has(key)) {
      throw new ApiError(400, "unknown_field", `Unsupported field: ${key}.`);
    }
  }

  return body;
}

function validateBranch(value) {
  if (typeof value !== "string" || !ALLOWED_BRANCHES.includes(value)) {
    throw new ApiError(
      400,
      "invalid_branch",
      `branch must be one of: ${ALLOWED_BRANCHES.join(", ")}.`,
    );
  }
  return value;
}

function validateBoard(value, boards) {
  if (typeof value !== "string" || !BOARD_RE.test(value)) {
    throw new ApiError(400, "invalid_board", "board must be a valid board env ID.");
  }
  if (!boards.envs.has(value)) {
    throw new ApiError(400, "unknown_board", `Unsupported board: ${value}.`);
  }
  return value;
}

// Approximate app-image size from the catalog model. Boards whose chip family
// has no calibrated base size are skipped (estimate returns 0).
function estimateImageBytes(model, appIds, board) {
  if (!model || !board) return 0;
  const baseMap = model.baseBytes && typeof model.baseBytes === "object" ? model.baseBytes : {};
  const base = Number(baseMap[board.chipFamily] || baseMap.default || 0);
  if (!Number.isFinite(base) || base <= 0) return 0;
  const perApp = model.appBytes && typeof model.appBytes === "object" ? model.appBytes : {};
  const baseApps = new Set(Array.isArray(model.baseApps) ? model.baseApps : []);
  let total = base;
  for (const id of appIds) {
    if (baseApps.has(id)) continue;
    const cost = Number(perApp[id] || 0);
    if (Number.isFinite(cost) && cost > 0) total += cost;
  }
  return Math.round(total);
}

function formatMib(bytes) {
  return (bytes / (1024 * 1024)).toFixed(2) + " MB";
}

function validateApps(value, catalog) {
  if (!Array.isArray(value)) {
    throw new ApiError(400, "invalid_apps", "apps must be an array of catalog IDs.");
  }
  if (value.length > MAX_APPS_PER_REQUEST) {
    throw new ApiError(
      400,
      "invalid_apps",
      `apps must contain at most ${MAX_APPS_PER_REQUEST} IDs.`,
    );
  }

  const selected = new Set();
  const unknown = new Set();

  for (const item of value) {
    if (typeof item !== "string") {
      throw new ApiError(400, "invalid_apps", "Every app ID must be a string.");
    }
    if (!APP_ID_RE.test(item) || !catalog.has(item)) {
      unknown.add(item);
      continue;
    }
    selected.add(item);
  }

  if (unknown.size > 0) {
    throw new ApiError(400, "unknown_app", "Unknown app ID(s) in apps.", {
      details: { unknown: [...unknown].sort() },
    });
  }

  // Locked apps are always part of the image. Clients may omit them, but
  // sending them back is accepted (the Set dedupes).
  for (const app of catalog.values()) {
    if (app.locked) selected.add(app.id);
  }

  const missing = new Set();
  for (const id of selected) {
    for (const requirement of catalog.get(id).requires) {
      if (!selected.has(requirement)) missing.add(requirement);
    }
  }

  if (missing.size > 0) {
    const sorted = [...missing].sort();
    throw new ApiError(
      400,
      "missing_dependencies",
      `Selected apps have unmet dependencies: ${sorted.join(", ")}.`,
      { details: { missing: sorted } },
    );
  }

  if (selected.size === 0) {
    throw new ApiError(400, "invalid_apps", "Select at least one app.");
  }

  return [...selected].sort();
}

function validateTurnstileToken(value) {
  if (
    value !== undefined &&
    (typeof value !== "string" || value.length > MAX_TURNSTILE_TOKEN_LENGTH)
  ) {
    throw new ApiError(400, "invalid_turnstile", "turnstileToken is invalid.");
  }
  return value;
}

/* -------------------------------------------------------------------------- */
/* Manifest loading and caching                                              */
/* -------------------------------------------------------------------------- */

function isPlainObject(value) {
  return value !== null && typeof value === "object" && !Array.isArray(value);
}

function resolveManifestUrl(value, fallback, label) {
  const raw = typeof value === "string" && value.trim() ? value.trim() : fallback;
  let url;
  try {
    url = new URL(raw);
  } catch {
    throw new Error(`${label} is not a valid URL`);
  }
  if (url.protocol !== "https:") {
    throw new Error(`${label} must use https`);
  }
  return url.toString();
}

async function fetchManifestJson(url, label) {
  // raw.githubusercontent can serve a stale branch copy for minutes after a
  // push. Bypass the edge cache so a catalog update is visible immediately.
  let target = url;
  try {
    const parsed = new URL(url);
    parsed.searchParams.set("cb", String(Date.now()));
    target = parsed.toString();
  } catch {
    /* keep the original URL */
  }
  const response = await fetch(target, {
    headers: {
      Accept: "application/json",
      "User-Agent": "bruce-custom-builder-worker",
    },
    cf: { cacheTtl: 0 },
    signal: AbortSignal.timeout(8000),
  });

  const raw = await response.text();
  if (!response.ok) {
    throw new Error(`${label} fetch failed with HTTP ${response.status}`);
  }
  if (new TextEncoder().encode(raw).byteLength > MAX_MANIFEST_BYTES) {
    throw new Error(`${label} manifest is too large`);
  }

  let data;
  try {
    data = JSON.parse(raw);
  } catch {
    throw new Error(`${label} manifest is not valid JSON`);
  }

  return { raw, data, fetchedAt: Date.now() };
}

function createManifestCache(label, loader) {
  let entry = null;
  let inflight = null;

  return async function get(env) {
    if (entry && Date.now() - entry.fetchedAt < MANIFEST_TTL_MS) {
      return entry;
    }
    if (inflight) return inflight;

    inflight = (async () => {
      try {
        const fresh = await loader(env);
        entry = fresh;
        return entry;
      } catch (error) {
        if (entry) {
          console.error(`${label} refresh failed; serving stale cache`, error);
          return entry;
        }
        throw error;
      }
    })();

    try {
      return await inflight;
    } finally {
      inflight = null;
    }
  };
}

function extractBoardEnvs(manifest) {
  const entries = [];

  if (Array.isArray(manifest)) {
    entries.push(...manifest);
  } else if (isPlainObject(manifest)) {
    for (const key of ["boards", "envs", "environments"]) {
      const value = manifest[key];
      if (Array.isArray(value)) {
        entries.push(...value);
      } else if (isPlainObject(value)) {
        entries.push(...Object.keys(value));
      }
    }
  }

  const envs = new Set();
  for (const item of entries) {
    let value;
    if (typeof item === "string") {
      value = item;
    } else if (isPlainObject(item)) {
      value = item.env ?? item.id ?? item.board;
    }
    if (typeof value === "string") {
      const board = value.trim();
      if (BOARD_RE.test(board)) envs.add(board);
    }
  }
  return envs;
}

function extractAppCatalog(manifest) {
  const entries = Array.isArray(manifest)
    ? manifest
    : isPlainObject(manifest) && Array.isArray(manifest.apps)
      ? manifest.apps
      : null;

  if (!entries) {
    throw new Error("apps manifest must be an array or an object with an apps array");
  }

  const catalog = new Map();
  for (const item of entries) {
    if (!isPlainObject(item)) continue;

    const id = typeof item.id === "string" ? item.id.trim() : "";
    if (!APP_ID_RE.test(id)) continue;
    if (catalog.has(id)) {
      throw new Error(`apps manifest contains duplicate ID: ${id}`);
    }

    const requires = Array.isArray(item.requires)
      ? [...new Set(item.requires.filter((required) => typeof required === "string"))]
      : [];

    catalog.set(id, {
      id,
      locked: item.locked === true,
      requires,
    });
  }

  if (catalog.size === 0) {
    throw new Error("apps manifest contains no valid apps");
  }

  // Fail loudly on a malformed catalog instead of silently dropping a
  // dependency that can never be satisfied.
  for (const app of catalog.values()) {
    for (const required of app.requires) {
      if (!catalog.has(required)) {
        throw new Error(`apps manifest: ${app.id} requires unknown app ${required}`);
      }
    }
  }

  return catalog;
}

const getBoards = createManifestCache("boards", async (env) => {
  const manifest = env.BOARDS_URL
    ? await fetchManifestJson(
        resolveManifestUrl(env.BOARDS_URL, DEFAULT_BOARDS_URL, "BOARDS_URL"),
        "boards",
      )
    : { raw: "", data: BOARDS_MANIFEST, fetchedAt: Date.now() };
  const envs = extractBoardEnvs(manifest.data);
  if (envs.size === 0) {
    throw new Error("boards manifest contains no env entries");
  }
  return { ...manifest, envs };
});

const getApps = createManifestCache("apps", async (env) => {
  const manifest = env.APPS_URL
    ? await fetchManifestJson(
        resolveManifestUrl(env.APPS_URL, DEFAULT_APPS_URL, "APPS_URL"),
        "apps",
      )
    : { raw: "", data: APPS_MANIFEST, fetchedAt: Date.now() };
  const catalog = extractAppCatalog(manifest.data);
  return { ...manifest, catalog };
});

/* -------------------------------------------------------------------------- */
/* GitHub helpers                                                            */
/* -------------------------------------------------------------------------- */

function githubConfig(env) {
  const repo = typeof env.GITHUB_REPO === "string" ? env.GITHUB_REPO.trim() : "";
  const token = typeof env.GITHUB_TOKEN === "string" ? env.GITHUB_TOKEN.trim() : "";
  if (!REPO_RE.test(repo) || !token) return null;
  return { repo, token };
}

function requireGithubConfig(env) {
  const config = githubConfig(env);
  if (!config) {
    throw new ApiError(
      500,
      "server_misconfigured",
      "GITHUB_REPO or GITHUB_TOKEN is not configured.",
    );
  }
  return config;
}

function githubHeaders(env, extra = {}) {
  return {
    Authorization: `Bearer ${String(env.GITHUB_TOKEN || "").trim()}`,
    Accept: "application/vnd.github+json",
    "X-GitHub-Api-Version": GITHUB_API_VERSION,
    "User-Agent": "bruce-custom-builder-worker",
    ...extra,
  };
}

async function githubJson(env, path, init = {}) {
  let response;
  try {
    response = await fetch(`${GITHUB_API}${path}`, {
      ...init,
      headers: githubHeaders(env, init.headers || {}),
      signal: init.signal || AbortSignal.timeout(10000),
    });
  } catch (error) {
    console.error("GitHub API request failed", error);
    throw new ApiError(502, "github_unavailable", "GitHub API is temporarily unavailable.");
  }

  let data = null;
  try {
    data = await response.json();
  } catch {
    // GitHub can return an empty/non-JSON body on some errors.
  }

  return { response, data };
}

async function dispatchWorkflow(env, { branch, board, apps, requestId }) {
  const { repo } = requireGithubConfig(env);

  const { response, data } = await githubJson(
    env,
    `/repos/${repo}/actions/workflows/${WORKFLOW_FILE}/dispatches`,
    {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        ref: branch,
        inputs: {
          board,
          apps: apps.join(","),
          branch,
          request_id: requestId,
        },
        return_run_details: true,
      }),
      signal: AbortSignal.timeout(15000),
    },
  );

  if (!response.ok) {
    console.error(
      "GitHub workflow dispatch failed",
      response.status,
      data && data.message ? data.message : "",
    );
    throw new Error(`GitHub dispatch failed with HTTP ${response.status}`);
  }

  const runId = Number(data && data.workflow_run_id);
  if (!Number.isSafeInteger(runId) || runId <= 0) {
    console.error("GitHub dispatch did not return workflow_run_id", data);
    throw new Error("GitHub dispatch did not return a workflow_run_id");
  }

  return runId;
}

async function fetchRun(env, repo, runId) {
  const { response, data } = await githubJson(
    env,
    `/repos/${repo}/actions/runs/${runId}`,
  );

  if (response.status === 404) {
    throw new ApiError(404, "run_not_found", "Build run not found.");
  }
  if (!response.ok) {
    console.error(
      "GitHub run lookup failed",
      response.status,
      data && data.message ? data.message : "",
    );
    throw new ApiError(502, "github_error", "GitHub API returned an error.");
  }

  const fullName = data && data.repository && data.repository.full_name;
  if (
    typeof fullName !== "string" ||
    fullName.toLowerCase() !== repo.toLowerCase()
  ) {
    // Never expose a run that belongs to a different repository.
    throw new ApiError(404, "run_not_found", "Build run not found.");
  }

  return data;
}

async function fetchFirstArtifactId(env, repo, runId) {
  try {
    const { response, data } = await githubJson(
      env,
      `/repos/${repo}/actions/runs/${runId}/artifacts?per_page=100`,
    );
    if (!response.ok) {
      console.error("GitHub artifact list failed", response.status);
      return null;
    }
    const artifact = Array.isArray(data && data.artifacts) ? data.artifacts[0] : null;
    const id = Number(artifact && artifact.id);
    return Number.isSafeInteger(id) && id > 0 ? id : null;
  } catch (error) {
    console.error("GitHub artifact list failed", error);
    return null;
  }
}

/* -------------------------------------------------------------------------- */
/* Quotas                                                                    */
/* -------------------------------------------------------------------------- */

function clientIp(request) {
  const ip = request.headers.get("CF-Connecting-IP");
  return ip && ip.trim() ? ip.trim() : "unknown";
}

function timingSafeEqual(a, b) {
  if (typeof a !== "string" || typeof b !== "string") return false;
  if (a.length !== b.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i++) diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  return diff === 0;
}

// Owner bypass for testing: set ADMIN_TOKEN as a Worker secret and send it in
// the X-Builder-Key header. Builds from that caller skip the daily quotas.
function isAdminRequest(request, env) {
  const configured =
    typeof env.ADMIN_TOKEN === "string" ? env.ADMIN_TOKEN.trim() : "";
  if (!configured) return false;
  const provided = request.headers.get("x-builder-key");
  return Boolean(provided) && timingSafeEqual(provided.trim(), configured);
}

async function sha256Hex(value) {
  const digest = await crypto.subtle.digest(
    "SHA-256",
    new TextEncoder().encode(value),
  );
  return [...new Uint8Array(digest)]
    .map((byte) => byte.toString(16).padStart(2, "0"))
    .join("");
}

function utcDay(now = new Date()) {
  return now.toISOString().slice(0, 10);
}

async function quotaKeysFor(env, ip, day) {
  // Hash the IP before using it in a KV key so raw addresses are not stored.
  const digest = await sha256Hex(ip);
  return {
    ipKey: `quota:ip:${day}:${digest}`,
    globalKey: `quota:global:${day}`,
  };
}

function parseCount(value) {
  const parsed = Number.parseInt(value || "0", 10);
  return Number.isFinite(parsed) && parsed > 0 ? parsed : 0;
}

async function readQuota(env, keys) {
  const [ipRaw, globalRaw] = await Promise.all([
    env.QUOTA.get(keys.ipKey),
    env.QUOTA.get(keys.globalKey),
  ]);
  return { ip: parseCount(ipRaw), global: parseCount(globalRaw) };
}

async function reserveQuota(env, keys, counts) {
  await Promise.all([
    env.QUOTA.put(keys.ipKey, String(counts.ip + 1), {
      expirationTtl: QUOTA_TTL_SECONDS,
    }),
    env.QUOTA.put(keys.globalKey, String(counts.global + 1), {
      expirationTtl: QUOTA_TTL_SECONDS,
    }),
  ]);
}

async function releaseQuota(env, keys) {
  const counts = await readQuota(env, keys);
  await Promise.all([
    counts.ip > 0
      ? env.QUOTA.put(keys.ipKey, String(counts.ip - 1), {
          expirationTtl: QUOTA_TTL_SECONDS,
        })
      : Promise.resolve(),
    counts.global > 0
      ? env.QUOTA.put(keys.globalKey, String(counts.global - 1), {
          expirationTtl: QUOTA_TTL_SECONDS,
        })
      : Promise.resolve(),
  ]);
}

function requireQuotaBinding(env) {
  if (
    !env.QUOTA ||
    typeof env.QUOTA.get !== "function" ||
    typeof env.QUOTA.put !== "function"
  ) {
    throw new ApiError(500, "server_misconfigured", "QUOTA KV binding is not configured.");
  }
}

function quotaExceeded(env, scope, limit, now) {
  return new ApiError(
    429,
    "quota_exceeded",
    scope === "ip"
      ? `Daily limit of ${limit} builds per IP reached; try again after 00:00 UTC.`
      : `Daily global build limit of ${limit} reached; try again after 00:00 UTC.`,
    {
      headers: { "Retry-After": String(secondsUntilUtcMidnight(now)) },
      details: { scope, limit },
    },
  );
}

/* -------------------------------------------------------------------------- */
/* Turnstile                                                                 */
/* -------------------------------------------------------------------------- */

async function verifyTurnstile(env, token, ip) {
  const secret =
    typeof env.TURNSTILE_SECRET === "string" ? env.TURNSTILE_SECRET.trim() : "";
  if (!secret) return;

  if (typeof token !== "string" || token.length === 0) {
    throw new ApiError(
      400,
      "turnstile_required",
      "A Turnstile token is required for this deployment.",
    );
  }

  const form = new URLSearchParams();
  form.set("secret", secret);
  form.set("response", token);
  if (ip && ip !== "unknown") form.set("remoteip", ip);

  let response;
  try {
    response = await fetch(TURNSTILE_VERIFY_URL, {
      method: "POST",
      headers: { "Content-Type": "application/x-www-form-urlencoded" },
      body: form,
      signal: AbortSignal.timeout(5000),
    });
  } catch (error) {
    console.error("Turnstile verification request failed", error);
    throw new ApiError(
      503,
      "turnstile_unavailable",
      "Turnstile verification is temporarily unavailable.",
    );
  }

  let data = null;
  try {
    data = await response.json();
  } catch {
    // Treat a malformed verification response as a failure.
  }

  if (!response.ok || !data || data.success !== true) {
    if (data && Array.isArray(data["error-codes"])) {
      console.error("Turnstile rejected token", data["error-codes"]);
    }
    throw new ApiError(403, "turnstile_failed", "Turnstile verification failed.");
  }
}

/* -------------------------------------------------------------------------- */
/* Route handlers                                                            */
/* -------------------------------------------------------------------------- */

async function handleBuild(request, env) {
  requireGithubConfig(env);
  requireQuotaBinding(env);

  const body = await readJsonObject(request);
  const branch = validateBranch(body.branch);
  const turnstileToken = validateTurnstileToken(body.turnstileToken);

  let boards;
  let appsManifest;
  try {
    [boards, appsManifest] = await Promise.all([getBoards(env), getApps(env)]);
  } catch (error) {
    console.error("Catalog load failed", error);
    throw new ApiError(
      503,
      "catalog_unavailable",
      "The board or app catalog is temporarily unavailable.",
    );
  }

  const board = validateBoard(body.board, boards);
  const selectedApps = validateApps(body.apps, appsManifest.catalog);
  const cf = request.cf || {};
  const asn = Number(cf.asn) || 0;
  if (asn > 0 && blockedAsns(env).includes(String(asn))) {
    throw new ApiError(
      403,
      "network_blocked",
      "Builds are not available from this network (VPN/hosting ASN).",
    );
  }

  const boardEntry = Array.isArray(boards.data)
    ? boards.data.find((entry) => entry && entry.env === board)
    : null;
  const sizeModel = appsManifest.data && appsManifest.data.sizeModel;
  const estimate = estimateImageBytes(sizeModel, selectedApps, boardEntry);
  const partition = boardEntry && Number(boardEntry.appPartition) > 0 ? Number(boardEntry.appPartition) : 0;
  if (estimate && partition && estimate > partition && body.allowOversize !== true) {
    throw new ApiError(
      413,
      "too_large",
      `That selection is about ${formatMib(estimate)}, but ${board} only has ` +
        `${formatMib(partition)} of app space. Remove some apps, or enable the override.`,
    );
  }

  const ip = clientIp(request);
  const admin = isAdminRequest(request, env);

  await verifyTurnstile(env, turnstileToken, ip);

  const requestId = crypto.randomUUID();
  const now = new Date();
  const day = utcDay(now);
  let keys = null;
  let reserved = false;

  if (!admin) {
    try {
      keys = await quotaKeysFor(env, ip, day);
    } catch (error) {
      console.error("Quota key generation failed", error);
      throw new ApiError(503, "quota_unavailable", "Build quota is temporarily unavailable.");
    }

    let counts;
    try {
      counts = await readQuota(env, keys);
    } catch (error) {
      console.error("Quota read failed", error);
      throw new ApiError(503, "quota_unavailable", "Build quota is temporarily unavailable.");
    }

    if (counts.ip >= QUOTA_PER_IP) throw quotaExceeded(env, "ip", QUOTA_PER_IP, now);
    if (counts.global >= QUOTA_GLOBAL) {
      throw quotaExceeded(env, "global", QUOTA_GLOBAL, now);
    }

    // Reserve before dispatch to make rapid parallel requests less likely to
    // bypass the limit. Roll the counters back if GitHub rejects the dispatch.
    try {
      await reserveQuota(env, keys, counts);
      reserved = true;
    } catch (error) {
      console.error("Quota reserve failed", error);
      throw new ApiError(503, "quota_unavailable", "Build quota is temporarily unavailable.");
    }
  }

  let runId;
  try {
    runId = await dispatchWorkflow(env, {
      branch,
      board,
      apps: selectedApps,
      requestId,
    });
  } catch (error) {
    console.error("Workflow dispatch failed", error);
    if (reserved && keys) {
      try {
        await releaseQuota(env, keys);
      } catch (releaseError) {
        console.error("Quota rollback failed", releaseError);
      }
    }
    throw new ApiError(
      502,
      "dispatch_failed",
      "GitHub Actions could not start the build.",
    );
  }

  await recordEvent(env, request, "build_start");
  await recordBuildAsn(env, request);
  return jsonResponse(env, { runId, requestId });
}

async function handleBuildStatus(env, runId) {
  const { repo } = requireGithubConfig(env);
  if (!RUN_ID_RE.test(runId)) {
    throw new ApiError(400, "invalid_run_id", "runId must be a numeric Actions run ID.");
  }

  const run = await fetchRun(env, repo, runId);
  let artifactId = null;

  if (run.status === "completed" && run.conclusion === "success") {
    artifactId = await fetchFirstArtifactId(env, repo, runId);
  }

  return jsonResponse(env, {
    runId: run.id ?? Number(runId),
    status: run.status ?? "unknown",
    conclusion: run.conclusion ?? null,
    artifactId,
    htmlUrl: typeof run.html_url === "string" ? run.html_url : null,
    createdAt: run.created_at ?? null,
    updatedAt: run.updated_at ?? null,
  });
}

function artifactFilename(name, runId) {
  const base = (
    typeof name === "string" && name.trim()
      ? name.trim()
      : `bruce-custom-${runId}`
  )
    .replace(/[^A-Za-z0-9._ -]+/g, "_")
    .replace(/\s+/g, " ")
    .slice(0, 100)
    .trim();

  const safe = base || `bruce-custom-${runId}`;
  return safe.toLowerCase().endsWith(".zip") ? safe : `${safe}.zip`;
}

async function handleArtifact(env, runId) {
  const { repo } = requireGithubConfig(env);
  if (!RUN_ID_RE.test(runId)) {
    throw new ApiError(400, "invalid_run_id", "runId must be a numeric Actions run ID.");
  }

  const run = await fetchRun(env, repo, runId);
  if (run.status !== "completed") {
    throw new ApiError(409, "build_not_ready", "The build has not completed yet.");
  }
  if (run.conclusion !== "success") {
    throw new ApiError(404, "artifact_not_found", "The build did not produce an artifact.");
  }

  const { response, data } = await githubJson(
    env,
    `/repos/${repo}/actions/runs/${runId}/artifacts?per_page=100`,
  );

  if (response.status === 404) {
    throw new ApiError(404, "artifact_not_found", "No artifact is available for this build.");
  }
  if (!response.ok) {
    console.error("GitHub artifact list failed", response.status);
    throw new ApiError(502, "github_error", "GitHub API returned an error.");
  }

  const artifact = Array.isArray(data && data.artifacts) ? data.artifacts[0] : null;
  if (!artifact) {
    throw new ApiError(404, "artifact_not_found", "No artifact is available for this build.");
  }
  if (artifact.expired === true) {
    throw new ApiError(410, "artifact_expired", "This build artifact has expired.");
  }

  const artifactId = Number(artifact.id);
  if (!Number.isSafeInteger(artifactId) || artifactId <= 0) {
    throw new ApiError(502, "artifact_not_found", "GitHub returned an invalid artifact.");
  }

  // The API responds with a redirect to a signed storage URL. Fetch it
  // manually so the Authorization header is never forwarded to that URL.
  let download;
  try {
    download = await fetch(
      `${GITHUB_API}/repos/${repo}/actions/artifacts/${artifactId}/zip`,
      {
        headers: githubHeaders(env),
        redirect: "manual",
        signal: AbortSignal.timeout(30000),
      },
    );
  } catch (error) {
    console.error("GitHub artifact download request failed", error);
    throw new ApiError(502, "artifact_download_failed", "GitHub artifact download failed.");
  }

  let upstream = download;

  if (download.status >= 300 && download.status < 400) {
    const location = download.headers.get("Location");
    if (!location) {
      throw new ApiError(502, "artifact_download_failed", "GitHub did not return a download URL.");
    }

    let target;
    try {
      target = new URL(location, GITHUB_API);
    } catch {
      throw new ApiError(502, "artifact_download_failed", "GitHub returned an invalid download URL.");
    }
    if (target.protocol !== "https:") {
      throw new ApiError(502, "artifact_download_failed", "GitHub returned an insecure download URL.");
    }

    try {
      upstream = await fetch(target.toString(), {
        redirect: "follow",
        signal: AbortSignal.timeout(60000),
      });
    } catch (error) {
      console.error("Signed artifact download failed", error);
      throw new ApiError(502, "artifact_download_failed", "Artifact storage download failed.");
    }
  } else if (!download.ok) {
    if (download.status === 410) {
      throw new ApiError(410, "artifact_expired", "This build artifact has expired.");
    }
    if (download.status === 404) {
      throw new ApiError(404, "artifact_not_found", "Artifact download not found.");
    }
    console.error("GitHub artifact download failed", download.status);
    throw new ApiError(502, "artifact_download_failed", "GitHub artifact download failed.");
  }

  if (!upstream.ok || !upstream.body) {
    console.error("Artifact storage download failed", upstream.status);
    throw new ApiError(502, "artifact_download_failed", "Artifact storage download failed.");
  }

  const headers = new Headers(corsHeaders(env));
  headers.set("Content-Type", "application/zip");
  headers.set(
    "Content-Disposition",
    `attachment; filename="${artifactFilename(artifact.name, runId)}"`,
  );
  headers.set("Cache-Control", "no-store");
  headers.set("X-Content-Type-Options", "nosniff");
  headers.set("Access-Control-Expose-Headers", "Content-Disposition");

  // Stream the ZIP through untouched; the browser extracts it client-side.
  // The runtime uses chunked encoding for ReadableStream bodies.
  return new Response(upstream.body, { status: 200, headers });
}

/* -------------------------------------------------------------------------- */
/* Usage stats (D1, aggregate only)                                          */
/* -------------------------------------------------------------------------- */

const EVENT_NAMES = new Set([
  "visit",
  "build_start",
  "build_success",
  "build_fail",
  "download",
  "install",
]);

function blockedAsns(env) {
  return String(env.BLOCKED_ASNS || "")
    .split(",")
    .map((value) => value.trim())
    .filter(Boolean);
}

async function recordEvent(env, request, name) {
  if (!env.DB || !EVENT_NAMES.has(name)) return;
  const day = utcDay();
  try {
    await env.DB.prepare(
      `INSERT INTO events (day, name, count) VALUES (?, ?, 1)
       ON CONFLICT(day, name) DO UPDATE SET count = count + 1`,
    )
      .bind(day, name)
      .run();

    // One row per hashed visitor per day, so "unique" is a real count.
    const ua = request.headers.get("user-agent") || "";
    const hash = await sha256Hex(
      `${clientIp(request)}|${ua}|${env.STATS_SALT || "bruce-builder"}`,
    );
    const inserted = await env.DB.prepare(
      "INSERT OR IGNORE INTO visitors (day, hash) VALUES (?, ?)",
    )
      .bind(day, hash)
      .run();
    if (inserted.meta && inserted.meta.changes > 0) {
      await env.DB.prepare(
        `INSERT INTO events (day, name, count) VALUES (?, 'unique', 1)
         ON CONFLICT(day, name) DO UPDATE SET count = count + 1`,
      )
        .bind(day)
        .run();
    }
  } catch (error) {
    console.error("stats write failed", error);
  }
}

async function recordBuildAsn(env, request) {
  if (!env.DB) return;
  const cf = request.cf || {};
  const asn = Number(cf.asn);
  if (!Number.isFinite(asn) || asn <= 0) return;
  const org = typeof cf.asOrganization === "string" ? cf.asOrganization : "";
  try {
    await env.DB.prepare(
      `INSERT INTO asns (day, asn, org, builds) VALUES (?, ?, ?, 1)
       ON CONFLICT(day, asn) DO UPDATE SET builds = builds + 1`,
    )
      .bind(utcDay(), asn, org)
      .run();
  } catch (error) {
    console.error("asn stats write failed", error);
  }
}

const EVENT_KEYS = new Set(["name"]);

async function handleEvent(request, env) {
  const body = await readJsonObject(request, EVENT_KEYS);
  const name = typeof body.name === "string" ? body.name.trim() : "";
  if (!EVENT_NAMES.has(name)) {
    throw new ApiError(400, "unknown_event", "Unknown event name.");
  }
  await recordEvent(env, request, name);
  return new Response(null, { status: 204, headers: corsHeaders(env) });
}

async function handleStats(request, env) {
  if (!isAdminRequest(request, env)) {
    throw new ApiError(401, "unauthorized", "The owner build key is required.");
  }
  if (!env.DB) {
    throw new ApiError(503, "stats_unavailable", "The stats database is not configured.");
  }
  const url = new URL(request.url);
  const days = Math.min(Math.max(Number.parseInt(url.searchParams.get("days") || "30", 10) || 30, 1), 90);
  const since = new Date(Date.now() - (days - 1) * 86400000).toISOString().slice(0, 10);

  const [events, visitors, asns] = await Promise.all([
    env.DB.prepare(
      "SELECT day, name, count FROM events WHERE day >= ? ORDER BY day DESC, name",
    )
      .bind(since)
      .all(),
    env.DB.prepare("SELECT day, COUNT(*) AS uniques FROM visitors WHERE day >= ? GROUP BY day ORDER BY day DESC")
      .bind(since)
      .all(),
    env.DB.prepare(
      `SELECT asn, org, SUM(builds) AS builds FROM asns WHERE day >= ?
       GROUP BY asn, org ORDER BY builds DESC LIMIT 25`,
    )
      .bind(since)
      .all(),
  ]);

  return jsonResponse(env, {
    ok: true,
    since,
    days,
    events: events.results || [],
    visitors: visitors.results || [],
    asns: asns.results || [],
  });
}

async function handleManifest(env, kind) {
  try {
    const manifest = kind === "boards" ? await getBoards(env) : await getApps(env);
    const headers = new Headers(corsHeaders(env));
    headers.set("Content-Type", "application/json; charset=utf-8");
    headers.set("Cache-Control", "public, max-age=300");
    headers.set("X-Content-Type-Options", "nosniff");
    const body =
      manifest.raw && manifest.raw.trim()
        ? manifest.raw
        : JSON.stringify(manifest.data);
    return new Response(body, { status: 200, headers });
  } catch (error) {
    console.error(`${kind} manifest unavailable`, error);
    return errorResponse(
      env,
      503,
      `${kind}_unavailable`,
      `The ${kind} manifest is temporarily unavailable.`,
    );
  }
}

/* -------------------------------------------------------------------------- */
/* Worker entry point                                                        */
/* -------------------------------------------------------------------------- */

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    const method = request.method.toUpperCase();
    const path = normalizePath(url.pathname);

    if (method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders(env) });
    }

    try {
      if (path === "/api/health") {
        assertMethod(method, ["GET"]);
        return jsonResponse(env, { ok: true });
      }

      if (path === "/api/boards") {
        assertMethod(method, ["GET"]);
        return await handleManifest(env, "boards");
      }

      if (path === "/api/apps") {
        assertMethod(method, ["GET"]);
        return await handleManifest(env, "apps");
      }

      if (path === "/api/event") {
        assertMethod(method, ["POST"]);
        return await handleEvent(request, env);
      }

      if (path === "/api/stats") {
        assertMethod(method, ["GET"]);
        return await handleStats(request, env);
      }

      if (path === "/api/build") {
        assertMethod(method, ["POST"]);
        return await handleBuild(request, env);
      }

      const buildMatch = path.match(/^\/api\/build\/([^/]+)$/);
      if (buildMatch) {
        assertMethod(method, ["GET"]);
        return await handleBuildStatus(env, buildMatch[1]);
      }

      const artifactMatch = path.match(/^\/api\/artifact\/([^/]+)$/);
      if (artifactMatch) {
        assertMethod(method, ["GET"]);
        return await handleArtifact(env, artifactMatch[1]);
      }

      return errorResponse(env, 404, "not_found", "Unknown endpoint.");
    } catch (error) {
      if (error instanceof ApiError) {
        return errorResponse(env, error.status, error.code, error.message, {
          headers: error.headers,
          details: error.details,
        });
      }
      console.error("Unhandled worker error", error);
      return errorResponse(env, 500, "internal_error", "Unexpected server error.");
    }
  },
};
