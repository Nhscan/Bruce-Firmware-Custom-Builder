// Deployment overrides for the Bruce custom firmware builder.
//
// This file is a plain script loaded before app.js, so the values below are
// available on window. Leave it empty when the site and the Worker share an
// origin (the default is "/api").
//
// Point the page at a Worker on another hostname:
window.BRUCE_API_BASE = "https://bruce-custom-builder.nhscan.workers.dev/api";
//
// Enable Cloudflare Turnstile (site key only, never the secret):
// window.TURNSTILE_SITE_KEY = "0x4AAAAAAA...";
