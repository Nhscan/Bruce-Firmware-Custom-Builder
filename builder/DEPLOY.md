# Deploying the builder (checklist)

This is the short, copy-paste version of the deployment section in
[`README.md`](README.md). Do this once; afterwards users only need the website.

You need:

- the public GitHub repo **Nhscan/Bruce-Firmware-Custom-Builder**
- a Cloudflare account (free plan is enough)
- a domain on Cloudflare (this project uses `computerfreek.com`)

Nothing here is committed to the repo: the GitHub token and the Turnstile
secret live only in Cloudflare.

---

## 1. GitHub fine-grained token

1. GitHub → Settings → Developer settings → **Fine-grained tokens** → Generate new.
2. Repository access: **Only select repositories** → `Nhscan/Bruce-Firmware-Custom-Builder`.
3. Permissions:
   - **Actions: Read and write** (dispatch workflows, read runs/artifacts)
   - **Contents: Read-only** (only needed if you later switch the Worker to read repo files)
   - Metadata: Read-only is added automatically.
4. Expiration: 90 days is fine; note the date.
5. Copy the `github_pat_...` value — you will paste it once as a Worker secret.

No other scopes. Do not create a classic token.

## 2. Cloudflare KV (quota counters)

```powershell
cd builder\worker
npx wrangler login
npx wrangler kv namespace create QUOTA
```

Copy the returned `id` into `wrangler.toml`:

```toml
[[kv_namespaces]]
binding = "QUOTA"
id = "the-returned-id"
```

## 3. Worker secrets and deploy

```powershell
cd builder\worker
npx wrangler secret put GITHUB_TOKEN      # paste the github_pat_... token
npx wrangler secret put TURNSTILE_SECRET  # optional, only if using Turnstile
npx wrangler deploy
```

Set `ALLOWED_ORIGIN` in `wrangler.toml` to the Pages origin before the final
deploy, for example `https://builder.computerfreek.com` (no trailing slash).
Keep `"*"` only while testing.

Optional custom domain: Worker → Settings → Domains & Routes → add
`api.computerfreek.com`, then set `window.BRUCE_API_BASE` in
`builder/web/config.js` to `https://api.computerfreek.com`.

## 4. Cloudflare Pages (the site)

- Create a Pages project from the GitHub repo.
- Framework preset: **None**
- Build command: *(empty)*
- Build output directory: `builder/web`
- Root directory: `/`

There is no build step: `boards.json`, `apps.json` and `config.js` are
committed next to `index.html`.

Add the custom domain (for example `builder.computerfreek.com`). Pages serves
HTTPS, which Web Serial requires.

If the Worker is on `computerfreek.com/api/*` instead of its own hostname,
leave `config.js` empty and add a Worker route for that hostname.

## 5. Turnstile (recommended)

1. Cloudflare dashboard → Turnstile → Add site → hostname of the Pages site.
2. Put the **site key** in `builder/web/config.js`:

   ```js
   window.TURNSTILE_SITE_KEY = "0x4AAAAAAA...";
   ```

3. Put the **secret key** in the Worker: `npx wrangler secret put TURNSTILE_SECRET`.
4. Redeploy Pages (edit `config.js`) and the Worker.

Without it the builder still works, but per-IP quotas are the only protection.

## 6. Verify

```powershell
# Worker is alive
curl https://api.computerfreek.com/api/health

# Manifests are served and cached
curl https://api.computerfreek.com/api/boards
curl https://api.computerfreek.com/api/apps

# One real build (replace the URL with your Worker)
curl -X POST https://api.computerfreek.com/api/build `
  -H "Content-Type: application/json" `
  -d '{"board":"lilygo-t-embed-cc1101","apps":["config","wifi","ble","files","scripts","clock"],"branch":"main"}'
```

Then open `https://builder.computerfreek.com`, pick the board, keep **Base**,
press build, wait, download, and try **Install via USB** in Chrome/Edge.

## 7. Ongoing

- Watch the Actions tab: each build is one run of **Custom firmware builder**.
- Rotate the PAT before it expires; update `GITHUB_TOKEN` with
  `npx wrangler secret put GITHUB_TOKEN` and redeploy if needed.
- Revoking the PAT immediately disables the builder.
- Quotas: 3 builds/IP/day and 100/day globally (KV, UTC day keys). Adjust
  `QUOTA_PER_IP` / `QUOTA_GLOBAL` in `builder/worker/src/index.js`.
- Public artifacts are downloadable by run id for 3 days; the Worker proxies
  them so the GitHub token never reaches the browser.

## Troubleshooting

| Symptom | Cause |
| --- | --- |
| `401` from `/api/build` | `GITHUB_TOKEN` missing/invalid or lacks Actions write |
| `400 unknown_board` / `unknown_app` | manifests out of date; run `python builder\gen_boards.py` |
| `400 missing_dependencies` | selection dropped a required app (e.g. `rf` for `rf_tools`) |
| `404 workflow not found` | `.github/workflows/custom-builder.yml` not on the default branch |
| `429` | daily quota reached; wait for UTC midnight or raise the limits |
| Build succeeds, install fails | use Chrome/Edge on desktop over HTTPS; Android is download-only |
| Turnstile loop | site key in `config.js` and secret in the Worker must be from the same widget |
