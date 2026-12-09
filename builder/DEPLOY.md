# Deploying the builder

The builder is deployed on Cloudflare Workers (the current form of Pages):
one Worker serves the API, one assets-only Worker serves the static site.
GitHub Actions does the compilation.

Live:

- site: `https://bruce-firmware-builder.nhscan.workers.dev`
- API: `https://bruce-custom-builder.nhscan.workers.dev`

You need:

- the public GitHub repo **Nhscan/Bruce-Firmware-Custom-Builder**
- a Cloudflare account with `wrangler login`
- one fine-grained GitHub token

Nothing secret is committed. The GitHub token exists only as a Worker secret.

---

## 1. GitHub fine-grained token

1. GitHub → Settings → Developer settings → **Fine-grained tokens** → Generate new.
2. Repository access: **Only select repositories** → `Nhscan/Bruce-Firmware-Custom-Builder`.
3. **Permissions → Repository permissions → Add permissions → Actions**, then set
   the Actions access dropdown to **Read and write**. Metadata stays read-only.
   Nothing else is needed.
4. Expiration: 90 days. Note the date.
5. Copy `github_pat_...` and keep it out of the repo and out of chat.

## 2. Cloudflare login and KV

```powershell
cd builder\worker
npx wrangler login
npx wrangler kv namespace create QUOTA
```

Put the returned id in `wrangler.toml`:

```toml
[[kv_namespaces]]
binding = "QUOTA"
id = "the-returned-id"
```

## 3. Worker API

```powershell
cd builder\worker
npx wrangler secret put GITHUB_TOKEN   # paste the token, or pipe it from a file
npx wrangler deploy
```

`wrangler.toml` holds the non-secret configuration:

- `GITHUB_REPO` — the repository that has `.github/workflows/custom-builder.yml`
- `ALLOWED_ORIGIN` — the site origin, with no trailing slash
- manifests are **bundled** into the Worker at deploy time (`../boards.json`,
  `../apps.json`), so a deploy always matches the committed catalog.
  `BOARDS_URL` / `APPS_URL` are optional overrides only.

Optional Turnstile: `npx wrangler secret put TURNSTILE_SECRET`, then set
`window.TURNSTILE_SITE_KEY` in `builder/web/config.js`.

Owner bypass (testing without the daily quota):

```powershell
# any long random string
npx wrangler secret put ADMIN_TOKEN
```

Paste that value into **Advanced → Owner build key** on the site. It is stored
in the browser's localStorage and sent as `X-Builder-Key`; matching requests
skip the per-IP and global quotas. Remove the secret to disable the bypass.

## 4. Static site

The site is an assets-only Worker defined by `builder/site.wrangler.jsonc`:

```powershell
cd builder
npx wrangler deploy -c site.wrangler.jsonc
```

`builder/web/config.js` points the page at the API:

```js
window.BRUCE_API_BASE = "https://bruce-custom-builder.nhscan.workers.dev/api";
```

When the API or site hostname changes, update both `config.js` and
`ALLOWED_ORIGIN`, then redeploy in either order.

## 5. Custom domains (optional)

Workers → `bruce-custom-builder` → Settings → Domains & Routes → add
`api.computerfreek.com`; same for `bruce-firmware-builder` with
`builder.computerfreek.com`. Then set `ALLOWED_ORIGIN` and
`window.BRUCE_API_BASE` to the new origins and redeploy.

## 6. Verify

```powershell
curl https://bruce-custom-builder.nhscan.workers.dev/api/health
curl https://bruce-custom-builder.nhscan.workers.dev/api/boards

curl -X POST https://bruce-custom-builder.nhscan.workers.dev/api/build `
  -H "Content-Type: application/json" `
  -d '{"board":"lilygo-t-embed-cc1101","apps":["config","wifi","ble","files","scripts","clock"],"branch":"main"}'
```

The POST returns `{"runId": ...}`. Poll `/api/build/<runId>` until `conclusion`
is `success`, then download `/api/artifact/<runId>` (a ZIP with the merged
factory image) or use the website.

## Usage stats (optional, already wired)

A small D1 database stores aggregate counters only:

```powershell
cd builder\worker
npx wrangler d1 create bruce-builder-stats
# put the returned id in wrangler.toml under [[d1_databases]]
npx wrangler d1 execute bruce-builder-stats --remote --file=schema.sql
npx wrangler deploy
```

- `POST /api/event` accepts `visit`, `build_start`, `build_success`, `build_fail`,
  `download`, `install`.
- `GET /api/stats?days=30` (needs **X-Builder-Key**) returns daily counts,
  unique visitors and the top build networks.
- Owner page: **/stats.html** on the site, paste the owner key.
- No raw IPs or cookies: uniques use a salted daily hash, ASNs are aggregate.
- `BLOCKED_ASNS` (comma list in `wrangler.toml`) refuses builds from chosen
  networks. Cloudflare has no true “VPN” flag, so this is approximate - use it
  for known ranges, and Cloudflare WAF/Bot Fight Mode for the rest.

## 7. Fit checks

- The browser can read the chip and flash size (**Connect board**) with
  esptool-js; incompatible chips and too-small flash are blocked, and
  incompatible boards are greyed out.
- `apps.json` includes a calibrated `sizeModel` (base image size per chip
  family plus per-app deltas, measured from real builds). The site shows
  "Estimated firmware X of Y app space" and the Worker rejects a selection
  that exceeds the board's app partition (`too_large`, 413) unless the explicit
  override is enabled.
- `build.py` also hard-fails and deletes the merged image when the app overflows
  the partition, so an oversized build can never be flashed.

## 8. Ongoing

- Every build is one **Custom firmware builder** run in the Actions tab.
- Quotas: 3 builds/IP/day, 100/day globally (KV, UTC day keys). Adjust
  `QUOTA_PER_IP` / `QUOTA_GLOBAL` in `builder/worker/src/index.js`.
- Rotate the token before it expires: `npx wrangler secret put GITHUB_TOKEN`,
  then `npx wrangler deploy`.
- Revoking the token disables builds immediately. The site keeps working.
- Artifacts are downloadable by run id for 3 days; the Worker proxies them so
  the GitHub token never reaches the browser.

## Actions storage

Public-repo Actions **minutes** are free, but **artifacts and caches** count
against the account's included storage (500 MB on Free, 1 GB on Pro).

- The builder intentionally does **not** cache `~/.platformio`; one such cache
  is ~1.4 GB. Builds are cold (~10-15 min) but cost no minutes.
- Artifacts are kept for **1 day** and are a few MB each.
- The inherited upstream workflows (Build and Push Releases, OR check-PR,
  Manual Build, PR Check) cached a full toolchain per board - 8 GB across 80
  entries in this fork. They are disabled on the fork; re-enable only if you
  accept the storage cost.

## Troubleshooting

| Symptom | Cause |
| --- | --- |
| `server_misconfigured` | `GITHUB_TOKEN` secret missing |
| `401` / `403` from build | token expired or lacks Actions read/write on the repo |
| `400 unknown_board` / `unknown_app` | manifests out of date; run `python builder\gen_boards.py` |
| `400 missing_dependencies` | selection dropped a required app (`rf` for `rf_tools`, etc.) |
| `429` | daily quota; wait for UTC midnight or raise the limits |
| CORS error in the browser | `ALLOWED_ORIGIN` must exactly match the site origin |
| `404 workflow not found` | the workflow is not on the default branch |
| Install fails | use desktop Chrome/Edge over HTTPS; Android is download-only |
