# Bruce Custom Builder Worker

Cloudflare Worker API for the static Bruce custom firmware builder. It is the
only component that holds a GitHub token. The browser sends board/app IDs, the
Worker validates them against the builder catalogs, dispatches
`.github/workflows/custom-builder.yml`, and proxies the resulting Actions
artifact ZIP back to the browser.

The Worker has no npm dependencies and uses module syntax.

## Files

| File | Purpose |
| --- | --- |
| `src/index.js` | Worker implementation (routing, validation, quotas, GitHub proxy) |
| `wrangler.toml` | Worker name, KV binding, vars, compatibility date |
| `README.md` | Setup and API contract |

## Security model

- `GITHUB_TOKEN` is a Worker secret. It is never sent to the browser and is
  never included in a response.
- Boards must exist in `boards.json`; apps must exist in `apps.json`; branches
  are limited to `main` and `bruce-rf-custom`.
- Build requests cannot pass firmware flags, refs, scripts, URLs, or arbitrary
  workflow inputs. Bodies are JSON-only, capped at 8 KiB, and unknown fields
  are rejected.
- Locked apps are added server-side and cannot be disabled by the client.
- App dependencies are validated before dispatch.
- Per-IP and global daily quotas are enforced through the `QUOTA` KV namespace.
- Turnstile is optional, but strongly recommended for a public deployment.
- The artifact proxy verifies that the run belongs to `GITHUB_REPO`, follows
  GitHub's signed download redirect without forwarding the token, and streams
  the ZIP unchanged.

## Prerequisites

1. A GitHub repository containing the firmware and the fixed workflow file:

   ```text
   .github/workflows/custom-builder.yml
   ```

   The workflow must exist on both `main` and `bruce-rf-custom`, accept these
   `workflow_dispatch` inputs, and upload one artifact:

   ```yaml
   on:
     workflow_dispatch:
       inputs:
         board:     { required: true, type: string }
         apps:      { required: true, type: string } # comma-separated IDs
         branch:    { required: true, type: string }
         request_id:{ required: true, type: string }
   ```

2. A fine-grained GitHub personal access token:
   - Repository access: **only** the builder repository.
   - Permissions: **Actions: Read and write** (needed for dispatch, run status,
     and artifact download).
   - No contents write access is needed.
   - If the repository belongs to an organization, authorize/approve the token
     for that organization.

3. A Cloudflare account with Wrangler available (`npx wrangler` works).

## Setup

```powershell
cd builder/worker

# 1. Log in to Cloudflare.
npx wrangler login

# 2. Create the quota namespace.
npx wrangler kv namespace create QUOTA

# 3. Copy the returned id into wrangler.toml:
#    [[kv_namespaces]]
#    binding = "QUOTA"
#    id = "<namespace id>"

# 4. Store the GitHub token as a Worker secret.
npx wrangler secret put GITHUB_TOKEN

# 5. Optional: enable Turnstile.
npx wrangler secret put TURNSTILE_SECRET

# 6. Set GITHUB_REPO / ALLOWED_ORIGIN / optional catalog URLs in wrangler.toml.

# 7. Deploy.
npx wrangler deploy
```

For local development, create `.dev.vars` next to `wrangler.toml` (do not commit
it) and run `npx wrangler dev`:

```ini
GITHUB_TOKEN=github_pat_...
TURNSTILE_SECRET=...
```

## Configuration

### Vars (`wrangler.toml`)

| Var | Required | Default | Notes |
| --- | --- | --- | --- |
| `GITHUB_REPO` | yes | example value | `owner/repo` containing the workflow |
| `ALLOWED_ORIGIN` | no | `*` | Single static-site origin, no trailing slash. Use `*` only for dev. |
| `BOARDS_URL` | no | raw `builder/boards.json` | HTTPS URL for the board manifest |
| `APPS_URL` | no | raw `builder/apps.json` | HTTPS URL for the app catalog |

### Secrets (`wrangler secret put`)

| Secret | Required | Notes |
| --- | --- | --- |
| `GITHUB_TOKEN` | yes | Fine-grained PAT, Actions read/write on the one repo only |
| `TURNSTILE_SECRET` | no | When set, every build requires a valid Turnstile token |

### KV binding

| Binding | Required | Notes |
| --- | --- | --- |
| `QUOTA` | yes | Stores per-IP and global daily counters |

## API contract

All JSON responses include CORS headers. Errors use this shape:

```json
{ "ok": false, "error": "code", "message": "Human-readable detail." }
```

Some errors add fields such as `unknown`, `missing`, `scope`, or `limit`.
Preflight `OPTIONS` requests return `204`.

### `GET /api/health`

```json
{ "ok": true }
```

### `GET /api/boards`

Returns the raw board manifest from `BOARDS_URL`. The Worker caches it in memory
for about one hour per isolate and also allows a short browser cache.

The expected shape is an array of board objects (object wrappers such as
`{"boards":[...]}` are also accepted):

```json
[
  {
    "env": "lilygo-t-embed-cc1101",
    "label": "LilyGo T-Embed CC1101",
    "board": "esp32s3",
    "chipFamily": "ESP32-S3"
  }
]
```

`env` is the value clients send as `board`. Unknown boards are rejected.

### `GET /api/apps`

Returns the raw app catalog from `APPS_URL` (same caching behaviour as boards).
This is a read-only convenience endpoint for the static builder page.

Expected shape:

```json
{
  "version": 1,
  "apps": [
    {
      "id": "rf_tools",
      "label": "RF Tools",
      "group": "Bruce fork",
      "flag": "BRUCE_APP_RF_TOOLS",
      "default": true,
      "requires": ["rf"],
      "description": "RF utilities."
    },
    {
      "id": "config",
      "label": "Settings / Config",
      "group": "Core",
      "flag": null,
      "locked": true,
      "default": true,
      "description": "Always included."
    }
  ]
}
```

The Worker uses `id`, `locked`, and `requires`. The `flag` field belongs to the
workflow's validation step; clients cannot send flags.

### `POST /api/build`

Request (the `Content-Type` must be `application/json`):

```json
{
  "board": "lilygo-t-embed-cc1101",
  "apps": ["rf_tools", "rf", "smart_home", "wifi"],
  "branch": "main",
  "turnstileToken": "optional-when-turnstile-is-not-configured"
}
```

Rules:

- `board` must be an exact `env` from the board manifest.
- `apps` must be an array of exact catalog IDs. IDs are deduplicated and sorted.
- Locked apps are added automatically. Clients may omit them; including them is
  accepted.
- Every selected app's `requires` list must be fully selected. Locked apps count
  as selected. Missing dependencies return `400` with `missing`:

  ```json
  {
    "ok": false,
    "error": "missing_dependencies",
    "message": "Selected apps have unmet dependencies: rf.",
    "missing": ["rf"]
  }
  ```

- Unknown IDs return `400` with `unknown`:

  ```json
  {
    "ok": false,
    "error": "unknown_app",
    "message": "Unknown app ID(s) in apps.",
    "unknown": ["not_a_real_app"]
  }
  ```

- `branch` must be exactly `main` or `dev`.
- `turnstileToken` is required only when `TURNSTILE_SECRET` is configured.
- Unknown JSON fields are rejected with `400 unknown_field`.

Successful response (`200`):

```json
{
  "runId": 12345678901,
  "requestId": "0f3c2a5e-8d2f-4b1e-9a4d-3f6c7e8a9b0c"
}
```

The workflow is dispatched with:

```json
{
  "ref": "main",
  "inputs": {
    "board": "lilygo-t-embed-cc1101",
    "apps": "config,rf,rf_tools,smart_home,wifi",
    "branch": "main",
    "request_id": "0f3c...b0c"
  },
  "return_run_details": true
}
```

`runId` comes from GitHub's `workflow_run_id`. The workflow must upload one
artifact; the Worker selects the first artifact reported by GitHub.

### `GET /api/build/<runId>`

Returns the GitHub Actions run state:

```json
{
  "runId": 12345678901,
  "status": "completed",
  "conclusion": "success",
  "artifactId": 987654321,
  "htmlUrl": "https://github.com/owner/repo/actions/runs/12345678901",
  "createdAt": "2026-01-01T12:00:00Z",
  "updatedAt": "2026-01-01T12:05:00Z"
}
```

- `status` is GitHub's value (`queued`, `in_progress`, `completed`, ...).
- `artifactId` is `null` until the run succeeds.
- A run from a different repository is never exposed; it returns `404`.

### `GET /api/artifact/<runId>`

Streams the first artifact ZIP with `Content-Type: application/zip` and
`Content-Disposition: attachment`. The browser unzips it; the Worker does not
unpack it.

- `409 build_not_ready` if the run has not completed.
- `404 artifact_not_found` if the run failed or has no artifact.
- `410 artifact_expired` if GitHub reports the artifact as expired.

Anyone who knows a run id can download that run's artifact. Run ids are not
secrets; add authentication if builds must be private.

## Quotas

Defaults:

- **3 builds per IP per UTC day**
- **100 builds globally per UTC day**

Implementation details:

- UTC date keys, e.g. `quota:global:2026-12-05` and
  `quota:ip:2026-12-05:<sha256 of client IP>`.
- IP addresses are hashed before being written to KV.
- Counters use an expiration TTL of about two days.
- Exceeding a limit returns `429 quota_exceeded` with a `Retry-After` header
  (seconds until the next UTC midnight) and `scope`/`limit` fields.
- A successful dispatch increments both counters. If GitHub rejects the
  dispatch, the Worker attempts a best-effort rollback.

Cloudflare KV is eventually consistent and has no atomic increment, so these are
soft limits under heavy concurrency. Turnstile is the recommended front-line
protection for a public deployment; a GitHub environment protection rule can
provide a hard final gate.

## Catalog and dependency errors

- `APPS_URL` defaults to
  `https://raw.githubusercontent.com/Nhscan/Bruce-Firmware-Custom-Builder/main/builder/apps.json`.
- The catalog is cached in memory for about one hour. If a refresh fails while a
  previous copy exists, the stale copy is used and the error is logged.
- Unknown IDs are rejected before any GitHub call.
- Dependencies are checked after locked apps are added.
- In the current catalog, `rf_tools` requires `rf`, `ir_remotes` requires
  `ir`, and `smart_home` requires `wifi`.
- Missing dependencies return `400 { "error": "missing_dependencies", "missing": [...] }`.
- The `default` field is a UI hint for the static page; the Worker does not
  require clients to send default apps.
- The workflow is responsible for translating catalog IDs into build flags
  (for example with `builder/validate_build.py`). The Worker never accepts flags
  from the client.

## Assumptions

- The fixed workflow exists at `.github/workflows/custom-builder.yml` on both
  `main` and `bruce-rf-custom`.
- The workflow accepts `board`, `apps`, `branch`, and `request_id` inputs and
  uploads exactly one artifact.
- `boards.json` is an array of objects with an `env` field (the actual fork
  manifest has this shape).
- `apps.json` is an object with an `apps` array.
- GitHub supports `return_run_details` on workflow dispatch and returns
  `workflow_run_id`.
- In-memory caches are per Worker isolate and can be evicted at any time.
