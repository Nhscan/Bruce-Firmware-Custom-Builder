"use strict";

/**
 * Owner stats page. Aggregated counts only: the Worker stores daily event
 * totals, a salted per-day visitor hash, and build counts per ASN. No raw IPs,
 * no cookies, no third-party analytics.
 */

const API_BASE = (() => {
  const raw = String(
    (typeof window !== "undefined" && window.BRUCE_API_BASE) || "/api"
  ).trim().replace(/\/+$/, "");
  if (!raw) return "/api";
  return /\/api$/.test(raw) ? raw : raw + "/api";
})();

const KEY_STORAGE = "bruce.builder.adminKey";
const LABELS = {
  visit: "Visits",
  unique: "Unique visitors",
  build_start: "Builds started",
  build_success: "Builds succeeded",
  build_fail: "Builds failed",
  download: "Downloads",
  install: "Install clicks",
};

const els = {
  key: document.getElementById("key"),
  days: document.getElementById("days"),
  load: document.getElementById("load"),
  status: document.getElementById("status"),
  error: document.getElementById("error"),
  summary: document.getElementById("summary"),
  tables: document.getElementById("tables"),
  daily: document.getElementById("daily"),
  asns: document.getElementById("asns"),
};

try {
  els.key.value = localStorage.getItem(KEY_STORAGE) || "";
} catch {
  /* ignore */
}

els.load.addEventListener("click", load);
els.key.addEventListener("keydown", (event) => {
  if (event.key === "Enter") load();
});

async function load() {
  hideError();
  const key = els.key.value.trim();
  if (!key) return showError("Enter the owner build key.");
  try {
    localStorage.setItem(KEY_STORAGE, key);
  } catch {
    /* ignore */
  }

  els.load.disabled = true;
  els.status.textContent = "Loading…";
  try {
    const days = els.days.value;
    const res = await fetch(`${API_BASE}/stats?days=${encodeURIComponent(days)}`, {
      headers: { accept: "application/json", "x-builder-key": key },
      cache: "no-store",
    });
    const data = await res.json().catch(() => ({}));
    if (!res.ok) {
      throw new Error(data.message || data.error || `HTTP ${res.status}`);
    }
    render(data);
    els.status.textContent = `Loaded ${data.events.length} rows since ${data.since}.`;
  } catch (err) {
    els.status.textContent = "";
    showError(err instanceof Error ? err.message : String(err));
  } finally {
    els.load.disabled = false;
  }
}

function render(data) {
  const totals = new Map();
  for (const row of data.events || []) {
    totals.set(row.name, (totals.get(row.name) || 0) + Number(row.count || 0));
  }

  const unique = (data.visitors || []).reduce(
    (sum, row) => sum + Number(row.uniques || 0),
    0
  );

  const cards = [];
  for (const [name, label] of Object.entries(LABELS)) {
    const value = name === "unique" ? unique : totals.get(name) || 0;
    cards.push(`<div class="stat-card"><strong>${format(value)}</strong><span>${label}</span></div>`);
  }
  els.summary.innerHTML = cards.join("");
  els.summary.hidden = false;

  const days = [...new Set((data.events || []).map((row) => row.day))].sort().reverse();
  const names = Object.keys(LABELS).filter((name) => name !== "unique");
  const byDay = new Map();
  for (const row of data.events || []) {
    if (!byDay.has(row.day)) byDay.set(row.day, new Map());
    byDay.get(row.day).set(row.name, Number(row.count || 0));
  }
  const uniqueByDay = new Map(
    (data.visitors || []).map((row) => [row.day, Number(row.uniques || 0)])
  );

  const head =
    "<tr><th>Day</th><th class=\"num\">Visits</th><th class=\"num\">Unique</th>" +
    names
      .filter((name) => name !== "visit")
      .map((name) => `<th class="num">${short(name)}</th>`)
      .join("") +
    "</tr>";
  const rows = days
    .map((day) => {
      const map = byDay.get(day) || new Map();
      const cells = names
        .filter((name) => name !== "visit")
        .map((name) => `<td class="num">${format(map.get(name) || 0)}</td>`)
        .join("");
      return `<tr><td>${day}</td><td class="num">${format(
        map.get("visit") || 0
      )}</td><td class="num">${format(uniqueByDay.get(day) || 0)}</td>${cells}</tr>`;
    })
    .join("");
  els.daily.innerHTML = `<table class="stats"><thead>${head}</thead><tbody>${rows}</tbody></table>`;

  const asnRows = (data.asns || [])
    .map(
      (row) =>
        `<tr><td>AS${row.asn}</td><td>${escapeHtml(row.org || "")}</td><td class="num">${format(
          row.builds
        )}</td></tr>`
    )
    .join("");
  els.asns.innerHTML = asnRows
    ? `<table class="stats"><thead><tr><th>ASN</th><th>Network</th><th class="num">Builds</th></tr></thead><tbody>${asnRows}</tbody></table>`
    : '<p class="hint">No build networks recorded yet.</p>';

  els.tables.hidden = false;
}

function short(name) {
  return name.replace("build_", "");
}

function format(value) {
  return Number(value || 0).toLocaleString();
}

function escapeHtml(value) {
  return String(value).replace(/[&<>"']/g, (ch) => ({
    "&": "&amp;",
    "<": "&lt;",
    ">": "&gt;",
    '"': "&quot;",
    "'": "&#39;",
  }[ch]));
}

function showError(message) {
  els.error.textContent = message;
  els.error.hidden = false;
}

function hideError() {
  els.error.hidden = true;
  els.error.textContent = "";
}
