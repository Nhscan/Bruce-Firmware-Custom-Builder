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
- `BOARDS_URL` / `APPS_URL` — raw manifests from `main`

Optional Turnstile: `npx wrangler secret put TURNSTILE_SECRET`, then set
`window.TURNSTILE_SITE_KEY` in `builder/web/config.js`.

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

## 7. Ongoing

- Every build is one **Custom firmware builder** run in the Actions tab.
- Quotas: 3 builds/IP/day, 100/day globally (KV, UTC day keys). Adjust
  `QUOTA_PER_IP` / `QUOTA_GLOBAL` in `builder/worker/src/index.js`.
- Rotate the token before it expires: `npx wrangler secret put GITHUB_TOKEN`,
  then `npx wrangler deploy`.
- Revoking the token disables builds immediately. The site keeps working.
- Artifacts are downloadable by run id for 3 days; the Worker proxies them so
  the GitHub token never reaches the browser.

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
