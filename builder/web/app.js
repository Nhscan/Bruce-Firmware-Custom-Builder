"use strict";

/**
 * Bruce Custom Firmware Builder
 *
 * Static, framework-free front end. Besides the ESP Web Tools module in
 * index.html, this file lazily loads fflate (ZIP extraction) and, only when a
 * site key is configured, the Cloudflare Turnstile widget.
 */

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

/**
 * Base URL of the Cloudflare Worker API, always ending in /api. Same-origin by
 * default. Override it in config.js, e.g. when the Worker is on its own host:
 *   window.BRUCE_API_BASE = "https://api.example.com";
 * A value that already ends in /api is used as-is.
 */
function normalizeApiBase(value) {
  const trimmed = String(value || "").trim().replace(/\/+$/, "");
  if (!trimmed) return "/api";
  return /\/api$/.test(trimmed) ? trimmed : trimmed + "/api";
}
const API_BASE = normalizeApiBase(
  typeof window !== "undefined" ? window.BRUCE_API_BASE || "/api" : "/api",
);

/**
 * Turnstile *site* key. Set it via `window.TURNSTILE_SITE_KEY` (or paste it
 * below) to enable the anti-abuse widget. Leave empty to disable Turnstile.
 * The matching secret key belongs in the Worker, never in this file.
 */
const TURNSTILE_SITE_KEY =
  (typeof window !== "undefined" && window.TURNSTILE_SITE_KEY) || "";

const ESPTOOL_URL = "https://unpkg.com/esptool-js@0.7.1/bundle.js";
const ADMIN_KEY_STORAGE = "bruce.builder.adminKey";

const APPS_URL = "./apps.json";
const BOARDS_URL = "./boards.json";
const LTE_SCANNER_BOARD = "lilygo-t-embed-cc1101-dual";

// Aggregate usage events; no cookies and no personal data.
function track(name) {
  try {
    const payload = JSON.stringify({ name });
    if (navigator.sendBeacon) {
      const ok = navigator.sendBeacon(
        `${API_BASE}/event`,
        new Blob([payload], { type: "application/json" })
      );
      if (ok) return;
    }
    fetch(`${API_BASE}/event`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: payload,
      keepalive: true,
    }).catch(() => {});
  } catch {
    /* analytics must never break the builder */
  }
}

function trackVisit() {
  try {
    if (sessionStorage.getItem("bruce.visited")) return;
    sessionStorage.setItem("bruce.visited", "1");
  } catch {
    /* storage disabled: still count the visit */
  }
  track("visit");
}

const POLL_INTERVAL_MS = 5_000;
const BUILD_TIMEOUT_MS = 30 * 60 * 1_000;
const REQUEST_TIMEOUT_MS = 30_000;
const ARTIFACT_TIMEOUT_MS = 120_000;
const ARTIFACT_RETRIES = 4;
const MAX_NETWORK_FAILURES = 5;
const MAX_RATE_LIMIT_RETRIES = 3;

const FFLATE_URL = "https://cdn.jsdelivr.net/npm/fflate@0.8.2/umd/index.js";
const TURNSTILE_SCRIPT_URL =
  "https://challenges.cloudflare.com/turnstile/v0/api.js?render=explicit";

const STEP_ORDER = ["dispatching", "queued", "building", "done"];

const PHASES = {
  idle: {
    title: "Ready to build",
    detail: "Choose a board and your apps, then start a build.",
    percent: 0,
    step: null,
    badge: "idle",
  },
  dispatching: {
    title: "Dispatching build…",
    detail: "Sending your configuration to the builder API.",
    percent: 8,
    step: "dispatching",
    badge: "running",
  },
  queued: {
    title: "Queued in GitHub Actions",
    detail: "Waiting for a runner to pick up the job.",
    percent: 25,
    step: "queued",
    badge: "running",
  },
  in_progress: {
    title: "Building firmware…",
    detail: "Compiling Bruce with your selected apps.",
    percent: 65,
    step: "building",
    badge: "running",
  },
  completed: {
    title: "Build complete",
    detail: "Your firmware is ready.",
    percent: 100,
    step: "done",
    badge: "success",
  },
};

// ---------------------------------------------------------------------------
// DOM + state
// ---------------------------------------------------------------------------

const els = {
  form: document.getElementById("build-form"),
  boardSelect: document.getElementById("board-select"),
  boardHint: document.getElementById("board-hint"),
  lteScannerBanner: document.getElementById("lte-scanner-banner"),
  lteScannerPick: document.getElementById("lte-scanner-pick"),
  lteScannerOption: document.getElementById("lte-scanner-option"),
  lteScannerCheck: document.getElementById("lte-scanner-check"),
  lteScannerNote: document.getElementById("lte-scanner-note"),
  connectBoard: document.getElementById("connect-board"),
  connectStatus: document.getElementById("connect-status"),
  sizeHint: document.getElementById("size-hint"),
  oversizeWrap: document.getElementById("oversize-wrap"),
  oversizeCheck: document.getElementById("oversize-check"),
  adminKey: document.getElementById("admin-key"),
  branchSelect: document.getElementById("branch-select"),
  presetsWrap: document.getElementById("presets-wrap"),
  presets: document.getElementById("presets"),
  presetDescription: document.getElementById("preset-description"),
  appsContainer: document.getElementById("apps-container"),
  appsError: document.getElementById("apps-error"),
  appsNote: document.getElementById("apps-note"),
  buildBtn: document.getElementById("build-btn"),
  buildBtnLabel: document.getElementById("build-btn-label"),
  formError: document.getElementById("form-error"),
  turnstileContainer: document.getElementById("turnstile-container"),
  turnstileError: document.getElementById("turnstile-error"),
  badge: document.getElementById("status-badge"),
  elapsed: document.getElementById("elapsed"),
  statusTitle: document.getElementById("status-title"),
  statusDetail: document.getElementById("status-detail"),
  progress: document.getElementById("progress"),
  progressFill: document.getElementById("progress-fill"),
  steps: Array.from(document.querySelectorAll("#steps .step")),
  statusError: document.getElementById("status-error"),
  runLink: document.getElementById("run-link"),
  log: document.getElementById("log"),
  clearLog: document.getElementById("clear-log"),
  result: document.getElementById("result"),
  fileName: document.getElementById("file-name"),
  fileSize: document.getElementById("file-size"),
  downloadLink: document.getElementById("download-link"),
  installButton: document.getElementById("install-button"),
  installNote: document.getElementById("install-note"),
};

const state = {
  boards: [],
  boardsReady: false,
  selectedBoard: null,
  detectedChip: "",
  detectedFlash: 0,
  allowOversize: false,
  sizeModel: null,

  apps: [],
  appMap: new Map(),
  selectedApps: new Set(),
  profiles: [],
  activePreset: "",
  appsReady: false,

  running: false,
  runToken: 0,
  runId: null,
  phase: "idle",
  currentStep: "dispatching",
  lastStatus: "",

  pollTimer: 0,
  elapsedTimer: 0,
  timeoutTimer: 0,
  startedAt: 0,
  networkFailures: 0,
  rateLimitRetries: 0,

  buildBoard: null,
  binUrl: "",
  manifestUrl: "",
  downloadName: "bruce-custom-firmware.bin",
  fflatePromise: null,

  turnstileSiteKey: "",
  turnstileWidgetId: null,
  turnstileToken: "",
};

// ---------------------------------------------------------------------------
// Boot
// ---------------------------------------------------------------------------

if (document.readyState === "loading") {
  document.addEventListener("DOMContentLoaded", init, { once: true });
} else {
  init();
}

function init() {
  bindEvents();
  resetStatus();
  initTurnstile();
  log("Builder ready.");
  trackVisit();
  loadBoards();
  loadApps();
}

function bindEvents() {
  els.form.addEventListener("submit", handleSubmit);
  els.boardSelect.addEventListener("change", handleBoardChange);
  if (els.lteScannerPick) {
    els.lteScannerPick.addEventListener("click", pickLteScannerBoard);
  }
  if (els.lteScannerCheck) {
    els.lteScannerCheck.addEventListener("change", handleLteScannerToggle);
  }
  els.connectBoard.addEventListener("click", detectBoard);
  try {
    els.adminKey.value = localStorage.getItem(ADMIN_KEY_STORAGE) || "";
  } catch {
    /* storage can be disabled */
  }
  els.adminKey.addEventListener("change", () => {
    try {
      const value = els.adminKey.value.trim();
      if (value) localStorage.setItem(ADMIN_KEY_STORAGE, value);
      else localStorage.removeItem(ADMIN_KEY_STORAGE);
    } catch {
      /* ignore */
    }
  });
  els.downloadLink.addEventListener("click", () => track("download"));
  els.installButton.addEventListener("click", () => track("install"));
  els.oversizeCheck.addEventListener("change", () => {
    state.allowOversize = els.oversizeCheck.checked;
    syncControls();
  });
  els.appsContainer.addEventListener("change", handleAppsChange);
  els.presets.addEventListener("click", handlePresetClick);
  els.clearLog.addEventListener("click", () => {
    els.log.textContent = "";
  });
  window.addEventListener("pagehide", cleanupUrls);
}

// ---------------------------------------------------------------------------
// Board list
// ---------------------------------------------------------------------------

async function loadBoards() {
  try {
    const res = await fetch(BOARDS_URL, {
      cache: "no-store",
      headers: { accept: "application/json" },
    });
    if (!res.ok) throw new Error(`HTTP ${res.status} while loading ${BOARDS_URL}`);

    const data = await res.json();
    if (!Array.isArray(data)) throw new Error(`${BOARDS_URL} must contain an array`);

    const boards = [];
    for (const item of data) {
      if (!item || typeof item.env !== "string" || !item.env.trim()) continue;
      const env = item.env.trim();
      boards.push({
        env,
        label:
          typeof item.label === "string" && item.label.trim()
            ? item.label.trim()
            : env,
        chipFamily:
          typeof item.chipFamily === "string" ? item.chipFamily.trim() : "",
        group: typeof item.group === "string" ? item.group.trim() : "",
        appPartition:
          Number.isFinite(item.appPartition) && item.appPartition > 0
            ? item.appPartition
            : 0,
        flashRequired:
          Number.isFinite(item.flashRequired) && item.flashRequired > 0
            ? item.flashRequired
            : 0,
      });
    }
    if (!boards.length) throw new Error(`${BOARDS_URL} contains no boards`);

    state.boards = boards;
    state.boardsReady = true;
    populateBoards(boards);
    els.boardHint.textContent = `${boards.length} board${
      boards.length === 1 ? "" : "s"
    } available.`;
    els.boardHint.classList.remove("is-error");
    updateLteBanner();
    updateLteScannerOption(null);
    log(`Loaded ${boards.length} boards.`);
    syncControls();
  } catch (err) {
    state.boards = [];
    state.boardsReady = false;
    state.selectedBoard = null;
    if (els.lteScannerBanner) els.lteScannerBanner.hidden = true;
    updateLteScannerOption(null);
    els.boardSelect.replaceChildren(
      new Option("Could not load board list", "")
    );
    els.boardSelect.disabled = true;
    els.boardHint.textContent = `Could not load ${BOARDS_URL} (${describeError(
      err
    )}). Generate it with builder/gen_boards.py and reload the page.`;
    els.boardHint.classList.add("is-error");
    log(`Could not load ${BOARDS_URL}: ${describeError(err)}`, "error");
    syncControls();
  }
}

function populateBoards(boards) {
  els.boardSelect.replaceChildren(new Option("Select your board.", ""));
  const groups = new Map();
  const makeOption = (board) => {
    const option = new Option(board.label, board.env);
    option.title = board.chipFamily
      ? `${board.env} - ${board.chipFamily}`
      : board.env;
    return option;
  };

  // Keep the dual-boot LTE scanner target at the top of the list so it is
  // easy to find among the other boards.
  const featured = boards.filter((board) => board.env === LTE_SCANNER_BOARD);
  if (featured.length) {
    const optgroup = document.createElement("optgroup");
    optgroup.label = "Featured - LTE Scanner (dual boot)";
    for (const board of featured) optgroup.append(makeOption(board));
    els.boardSelect.append(optgroup);
  }

  for (const board of boards) {
    if (board.env === LTE_SCANNER_BOARD) continue;
    const option = makeOption(board);
    if (board.group) {
      if (!groups.has(board.group)) {
        const optgroup = document.createElement("optgroup");
        optgroup.label = board.group;
        groups.set(board.group, optgroup);
        els.boardSelect.append(optgroup);
      }
      groups.get(board.group).append(option);
    } else {
      els.boardSelect.append(option);
    }
  }

  els.boardSelect.value = "";
  els.boardSelect.disabled = false;
}

function pickLteScannerBoard() {
  if (!state.boards.some((board) => board.env === LTE_SCANNER_BOARD)) return;
  els.boardSelect.value = LTE_SCANNER_BOARD;
  handleBoardChange();
  els.boardSelect.focus();
  log("Selected LTE Scanner (dual boot) - Lilygo T-Embed CC1101.");
}

function handleLteScannerToggle() {
  if (!els.lteScannerCheck) return;
  const checked = els.lteScannerCheck.checked;
  const target = checked ? LTE_SCANNER_BOARD : "lilygo-t-embed-cc1101";
  if (!state.boards.some((board) => board.env === target)) return;
  els.boardSelect.value = target;
  handleBoardChange();
  log(
    checked
      ? "LTE Scanner enabled: scanner goes into ota_1 (dual boot)."
      : "LTE Scanner disabled: single-boot T-Embed build."
  );
}

function updateLteBanner() {
  if (!els.lteScannerBanner) return;
  const has = state.boards.some((board) => board.env === LTE_SCANNER_BOARD);
  const selectedDual =
    state.selectedBoard && state.selectedBoard.env === LTE_SCANNER_BOARD;
  els.lteScannerBanner.hidden = !has || Boolean(selectedDual);
}

function updateLteScannerOption(board) {
  if (!els.lteScannerOption || !els.lteScannerCheck || !els.lteScannerNote) {
    return;
  }
  if (!board) {
    els.lteScannerOption.hidden = true;
    els.lteScannerNote.hidden = true;
    els.lteScannerCheck.checked = false;
    return;
  }
  const isSingle = board.env === "lilygo-t-embed-cc1101";
  const isDual = board.env === LTE_SCANNER_BOARD;
  const supported = isSingle || isDual;
  els.lteScannerOption.hidden = false;
  els.lteScannerCheck.disabled = !supported;
  els.lteScannerCheck.checked = isDual;
  els.lteScannerNote.hidden = false;
  if (isSingle) {
    els.lteScannerNote.textContent =
      "Adds the receive-only LTE cell scanner in a second OTA slot (dual boot: Bruce + scanner).";
  } else if (isDual) {
    els.lteScannerNote.textContent =
      "Dual-boot image: Bruce in ota_0 and the LTE scanner in ota_1. Pick Full or your own apps above.";
  } else {
    const chip = board.chipFamily || "this chip";
    const s3 = /ESP32-S3/i.test(chip);
    const flash = board.flashRequired ? `${formatMB(board.flashRequired)} flash` : "flash";
    if (!s3) {
      els.lteScannerNote.textContent =
        `LTE Scanner needs an ESP32-S3 board (NoModem uses the ESP32-S3 Wi-Fi radio as an SDR). ${board.label} is ${chip} with ${flash}, so it cannot run it.`;
    } else if (board.flashRequired && board.flashRequired < 8 * 1024 * 1024) {
      els.lteScannerNote.textContent =
        `LTE Scanner needs more flash for a dual-boot layout; ${board.label} has ${flash}.`;
    } else {
      els.lteScannerNote.textContent =
        `LTE Scanner dual-boot is not ported to ${board.label} yet. It needs a dual-slot partition table and a scanner UI for this board's display/buttons (ESP32-S3 boards with 16 MB flash are candidates).`;
    }
  }
}

function handleBoardChange() {
  state.selectedBoard =
    state.boards.find((board) => board.env === els.boardSelect.value) || null;
  state.allowOversize = false;
  if (els.oversizeCheck) els.oversizeCheck.checked = false;
  updateBoardMeta();
  updateLteBanner();
  syncControls();
}

function updateBoardMeta() {
  if (!state.selectedBoard) {
    els.boardHint.textContent = `${state.boards.length} board${
      state.boards.length === 1 ? "" : "s"
    } available.`;
    els.boardHint.classList.remove("is-error");
    updateLteScannerOption(null);
    return;
  }

  const board = state.selectedBoard;
  updateLteScannerOption(board);
  const bits = [board.env];
  if (board.chipFamily) bits.push(board.chipFamily);
  if (board.appPartition) bits.push(`${formatMB(board.appPartition)} app space`);
  els.boardHint.textContent = board.chipFamily
    ? bits.join(" - ")
    : `${board.env} - chip family not declared in boards.json`;
  els.boardHint.classList.toggle("is-error", !board.chipFamily);
}


// ---------------------------------------------------------------------------
// Board detection + size estimate
// ---------------------------------------------------------------------------

function formatMB(bytes) {
  if (!Number.isFinite(bytes) || bytes <= 0) return "?";
  const mb = bytes / (1024 * 1024);
  return `${mb >= 10 ? mb.toFixed(0) : mb.toFixed(2)} MB`;
}

function parseFlashSize(text) {
  if (typeof text !== "string") return 0;
  const match = text.trim().match(/^(\d+(?:\.\d+)?)\s*(MB|Mbit|KB|Kbit)/i);
  if (!match) return 0;
  const value = Number.parseFloat(match[1]);
  const unit = match[2].toLowerCase();
  const bytes =
    unit === "mb" ? value * 1024 * 1024
    : unit === "mbit" ? (value * 1024 * 1024) / 8
    : unit === "kb" ? value * 1024
    : (value * 1024) / 8;
  return Math.round(bytes);
}

function estimateBytes() {
  const model = state.sizeModel;
  const board = state.selectedBoard;
  if (!model || !board || !state.appsReady) return 0;
  const baseMap = model.baseBytes || {};
  const base = Number(baseMap[board.chipFamily] || baseMap.default || 0);
  if (!base) return 0;
  const perApp = model.appBytes || {};
  const baseApps = new Set(Array.isArray(model.baseApps) ? model.baseApps : []);
  let total = base;
  for (const id of state.selectedApps) {
    if (baseApps.has(id)) continue;
    total += Number(perApp[id] || 0);
  }
  return Math.round(total);
}

function compatibility() {
  const board = state.selectedBoard;
  const detectedChip = state.detectedChip;
  const detectedFlash = state.detectedFlash;
  const estimate = estimateBytes();
  const partition = board && board.appPartition ? board.appPartition : 0;
  return {
    detectedChip,
    detectedFlash,
    estimate,
    partition,
    chipMismatch: Boolean(
      detectedChip && board && board.chipFamily && detectedChip !== board.chipFamily
    ),
    flashTooSmall: Boolean(
      detectedFlash && board && board.flashRequired && board.flashRequired > detectedFlash
    ),
    oversize: Boolean(estimate && partition && estimate > partition),
  };
}

function applyDetectedToBoards() {
  const chip = state.detectedChip;
  for (const option of els.boardSelect.querySelectorAll("option")) {
    if (!option.value) continue;
    const board = state.boards.find((entry) => entry.env === option.value);
    option.disabled = Boolean(chip && board && board.chipFamily && board.chipFamily !== chip);
  }
}

async function detectBoard() {
  if (!("serial" in navigator)) {
    els.connectStatus.textContent =
      "This browser has no Web Serial. Use desktop Chrome or Edge over HTTPS.";
    els.connectStatus.classList.add("is-error");
    return;
  }
  els.connectBoard.disabled = true;
  els.connectStatus.classList.remove("is-error");
  els.connectStatus.textContent = "Connecting… choose the board's serial port.";
  let port = null;
  let transport = null;
  try {
    port = await navigator.serial.requestPort();
    const mod = await import(ESPTOOL_URL);
    const terminal = {
      clean() {},
      writeLine(line) {
        if (line) console.debug("[esptool]", line);
      },
      write(line) {
        if (line) console.debug("[esptool]", line);
      },
    };
    transport = new mod.Transport(port, false, true);
    const loader = new mod.ESPLoader({ transport, baudrate: 115200, terminal });
    await loader.main();
    const chip = loader.chip && loader.chip.CHIP_NAME ? loader.chip.CHIP_NAME : "";
    let flashBytes = 0;
    try {
      flashBytes = parseFlashSize(await loader.detectFlashSize());
    } catch (err) {
      console.debug("flash size detection failed", err);
    }
    state.detectedChip = chip;
    state.detectedFlash = flashBytes;
    applyDetectedToBoards();
    const bits = [];
    if (chip) bits.push(chip);
    if (flashBytes) bits.push(`${formatMB(flashBytes)} flash`);
    els.connectStatus.textContent = bits.length
      ? `Detected ${bits.join(", ")}. Incompatible boards are greyed out.`
      : "Connected, but the chip could not be identified.";
    els.connectStatus.classList.toggle("is-error", !bits.length);
    log(`Detected ${bits.join(", ") || "unknown chip"}.`);
    updateBoardMeta();
  } catch (err) {
    els.connectStatus.textContent = `Could not read the board: ${describeError(err)}`;
    els.connectStatus.classList.add("is-error");
  } finally {
    try {
      if (transport) await transport.disconnect();
    } catch {
      /* ignore */
    }
    try {
      if (port) await port.close();
    } catch {
      /* ignore */
    }
    els.connectBoard.disabled = false;
    syncControls();
  }
}

// ---------------------------------------------------------------------------
// App catalog
// ---------------------------------------------------------------------------

async function loadApps() {
  try {
    const res = await fetch(APPS_URL, {
      cache: "no-store",
      headers: { accept: "application/json" },
    });
    if (!res.ok) throw new Error(`HTTP ${res.status} while loading ${APPS_URL}`);

    const data = await res.json();
    if (!data || !Array.isArray(data.apps)) {
      throw new Error(`${APPS_URL} is missing an "apps" array`);
    }
    state.sizeModel =
      data.sizeModel && typeof data.sizeModel === "object"
        ? data.sizeModel
        : null;

    const apps = [];
    const seen = new Set();
    for (const raw of data.apps) {
      if (!raw || typeof raw.id !== "string" || !raw.id.trim()) continue;
      const id = raw.id.trim();
      if (seen.has(id)) continue;
      seen.add(id);

      apps.push({
        id,
        label:
          typeof raw.label === "string" && raw.label.trim()
            ? raw.label.trim()
            : id,
        group:
          typeof raw.group === "string" && raw.group.trim()
            ? raw.group.trim()
            : "Other",
        flag: typeof raw.flag === "string" ? raw.flag : null,
        locked: raw.locked === true,
        default: raw.default === true,
        requires: Array.isArray(raw.requires)
          ? raw.requires.filter((req) => typeof req === "string" && req.trim())
          : [],
        description:
          typeof raw.description === "string" ? raw.description.trim() : "",
      });
    }
    if (!apps.length) throw new Error(`${APPS_URL} contains no apps`);

    const profiles = [];
    if (Array.isArray(data.profiles)) {
      const seenProfiles = new Set();
      for (const raw of data.profiles) {
        if (!raw || typeof raw.id !== "string" || !raw.id.trim()) continue;
        const id = raw.id.trim();
        if (seenProfiles.has(id)) continue;
        seenProfiles.add(id);

        const profileApps = Array.isArray(raw.apps)
          ? raw.apps
              .filter((appId) => typeof appId === "string" && appId.trim())
              .map((appId) => appId.trim())
          : [];
        if (!profileApps.length) continue;

        profiles.push({
          id,
          label:
            typeof raw.label === "string" && raw.label.trim()
              ? raw.label.trim()
              : id,
          description:
            typeof raw.description === "string" ? raw.description.trim() : "",
          apps: profileApps,
        });
      }
    }

    state.apps = apps;
    state.appMap = new Map(apps.map((app) => [app.id, app]));
    state.profiles = profiles;

    // Apply the "base" profile on load. If the catalog has no base profile,
    // fall back to the per-app default flags.
    const baseProfile = profiles.find((profile) => profile.id === "base");
    if (baseProfile) {
      state.selectedApps = selectionForProfile(baseProfile);
      state.activePreset = baseProfile.id;
    } else {
      state.selectedApps = defaultSelection();
      state.activePreset = "custom";
    }

    state.appsReady = true;
    renderApps();
    renderPresets();
    syncAppCheckboxes();
    els.appsError.hidden = true;
    els.appsError.textContent = "";

    const lockedCount = apps.filter((app) => app.locked).length;
    const activeProfile = profiles.find(
      (profile) => profile.id === state.activePreset
    );
    log(
      `Loaded ${apps.length} apps (${state.selectedApps.size} selected, ${lockedCount} locked)${
        activeProfile ? ` · preset: ${activeProfile.label}` : ""
      }.`
    );
    syncControls();
  } catch (err) {
    state.apps = [];
    state.appMap = new Map();
    state.selectedApps = new Set();
    state.profiles = [];
    state.activePreset = "";
    state.appsReady = false;
    els.presetsWrap.hidden = true;
    els.presets.replaceChildren();

    const loading = document.getElementById("apps-loading");
    if (loading) loading.remove();
    els.appsContainer.replaceChildren();

    els.appsError.textContent = `Could not load the app catalog from ${APPS_URL} (${describeError(
      err
    )}). The build form is disabled; fix the deployment and reload the page.`;
    els.appsError.hidden = false;
    log(`Could not load ${APPS_URL}: ${describeError(err)}`, "error");
    syncControls();
  }
}

function renderApps() {
  const groups = new Map();
  for (const app of state.apps) {
    if (!groups.has(app.group)) groups.set(app.group, []);
    groups.get(app.group).push(app);
  }

  const wrapper = document.createElement("div");
  wrapper.className = "app-groups";

  let groupIndex = 0;
  for (const [groupName, apps] of groups) {
    const section = document.createElement("section");
    section.className = "app-group";

    const title = document.createElement("h3");
    title.className = "app-group-title";
    title.id = `app-group-${groupIndex}`;
    title.textContent = groupName;
    section.setAttribute("aria-labelledby", title.id);

    const list = document.createElement("div");
    list.className = "app-list";
    for (const app of apps) list.append(createAppItem(app));

    section.append(title, list);
    wrapper.append(section);
    groupIndex += 1;
  }

  els.appsContainer.replaceChildren(wrapper);
}

function defaultSelection() {
  const selected = new Set();
  for (const app of state.apps) {
    if (app.locked || app.default) selected.add(app.id);
  }
  for (const id of Array.from(selected)) {
    addDependencies(id, selected);
  }
  return selected;
}

function selectionForProfile(profile) {
  const selected = new Set();

  for (const appId of profile.apps) {
    if (appId === "all") {
      for (const app of state.apps) selected.add(app.id);
      break;
    }
    if (state.appMap.has(appId)) {
      selected.add(appId);
    } else {
      console.warn(
        `apps.json: profile "${profile.id}" references unknown app "${appId}"`
      );
    }
  }

  // Locked apps are always included, regardless of the profile contents.
  for (const app of state.apps) {
    if (app.locked) selected.add(app.id);
  }
  for (const id of Array.from(selected)) {
    addDependencies(id, selected);
  }

  return selected;
}

function renderPresets() {
  els.presets.replaceChildren();

  for (const profile of state.profiles) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "preset-btn";
    button.dataset.preset = profile.id;
    button.textContent = profile.label;
    if (profile.description) button.title = profile.description;
    els.presets.append(button);
  }

  const custom = document.createElement("button");
  custom.type = "button";
  custom.className = "preset-btn preset-btn-custom";
  custom.dataset.preset = "custom";
  custom.textContent = "Custom";
  custom.title = "Keep the current selection without applying a preset.";
  els.presets.append(custom);

  els.presetsWrap.hidden = false;
  updatePresetUI();
}

function handlePresetClick(event) {
  const button = event.target.closest("button[data-preset]");
  if (!button || state.running) return;

  const presetId = button.dataset.preset;
  if (presetId === "custom") {
    state.activePreset = "custom";
    setAppsNote("");
    updatePresetUI();
    return;
  }

  applyProfile(presetId);
}

function applyProfile(presetId, { announce = true } = {}) {
  const profile = state.profiles.find((item) => item.id === presetId);
  if (!profile) return;

  // Remember the target set so dependency additions can be explained.
  const target = new Set();
  for (const appId of profile.apps) {
    if (appId === "all") {
      for (const app of state.apps) target.add(app.id);
      break;
    }
    if (state.appMap.has(appId)) target.add(appId);
  }
  for (const app of state.apps) {
    if (app.locked) target.add(app.id);
  }

  state.selectedApps = selectionForProfile(profile);
  state.activePreset = profile.id;

  syncAppCheckboxes();
  updatePresetUI();

  if (!announce) {
    setAppsNote("");
    return;
  }

  const added = state.apps.filter(
    (app) => state.selectedApps.has(app.id) && !target.has(app.id)
  );
  if (added.length) {
    setAppsNote(
      `${profile.label} also selected ${listLabels(
        added
      )} to satisfy dependencies.`
    );
  } else {
    setAppsNote("");
  }
  log(`Applied preset: ${profile.label}.`);
}

function updatePresetUI() {
  const buttons = els.presets.querySelectorAll("button[data-preset]");
  for (const button of buttons) {
    const active = button.dataset.preset === state.activePreset;
    button.classList.toggle("is-active", active);
    button.setAttribute("aria-pressed", active ? "true" : "false");
  }

  const profile = state.profiles.find(
    (item) => item.id === state.activePreset
  );
  let description = "";
  if (state.activePreset === "custom") {
    description = "Custom selection — no preset applied.";
  } else if (profile) {
    description = profile.description;
  }
  els.presetDescription.textContent = description;
  els.presetDescription.hidden = !description;
}

function createAppItem(app) {
  const label = document.createElement("label");
  label.className = "check app-item";
  label.dataset.appId = app.id;

  const input = document.createElement("input");
  input.type = "checkbox";
  input.name = "apps";
  input.value = app.id;

  if (app.locked) {
    input.checked = true;
    input.disabled = true;
    label.classList.add("is-locked");
  }

  const body = document.createElement("span");
  body.className = "check-body";

  const titleRow = document.createElement("span");
  titleRow.className = "check-title-row";

  const title = document.createElement("span");
  title.className = "check-title";
  title.textContent = app.label;
  titleRow.append(title);

  if (app.locked) {
    const lockNote = document.createElement("span");
    lockNote.className = "lock-note";
    lockNote.textContent = "Always included";
    titleRow.append(lockNote);
  }

  const desc = document.createElement("span");
  desc.className = "check-desc";
  desc.textContent = app.description;

  body.append(titleRow, desc);
  label.append(input, body);
  return label;
}

function syncAppCheckboxes() {
  const inputs = els.appsContainer.querySelectorAll('input[name="apps"]');
  for (const input of inputs) {
    const app = state.appMap.get(input.value);
    if (!app) continue;
    input.checked = app.locked || state.selectedApps.has(app.id);
    input.disabled = app.locked || state.running;
    const item = input.closest(".app-item");
    if (item) item.classList.toggle("is-selected", input.checked);
  }
}

function handleAppsChange(event) {
  const input = event.target;
  if (!(input instanceof HTMLInputElement) || input.name !== "apps") return;

  const app = state.appMap.get(input.value);
  if (!app || app.locked || state.running) {
    syncAppCheckboxes();
    return;
  }

  if (input.checked) {
    state.activePreset = "custom";
    updatePresetUI();
    state.selectedApps.add(app.id);
    const added = addDependencies(app.id, state.selectedApps);
    if (added.length) {
      setAppsNote(
        `Also selected ${listLabels(added)} because ${app.label} requires ${
          added.length === 1 ? "it" : "them"
        }.`
      );
    } else {
      setAppsNote("");
    }
  } else {
    // Locked apps cannot be changed, so their dependency chain is protected.
    const lockedDependents = findLockedDependents(app.id);
    if (lockedDependents.length) {
      state.selectedApps.add(app.id);
      setAppsNote(
        `${app.label} is required by ${listLabels(
          lockedDependents
        )} (always included), so it cannot be unchecked.`,
        true
      );
      syncAppCheckboxes();
      return;
    }

    state.activePreset = "custom";
    updatePresetUI();
    state.selectedApps.delete(app.id);
    const dependents = collectSelectedDependents(app.id);
    for (const dependent of dependents) {
      state.selectedApps.delete(dependent.id);
    }

    if (dependents.length) {
      setAppsNote(
        `${listLabels(dependents)} ${
          dependents.length === 1 ? "was" : "were"
        } also unselected because ${
          dependents.length === 1 ? "it requires" : "they require"
        } ${app.label}.`
      );
    } else {
      setAppsNote("");
    }
  }

  syncAppCheckboxes();
}

function addDependencies(id, selected) {
  const app = state.appMap.get(id);
  if (!app) return [];

  const added = [];
  const visited = new Set([id]);
  const stack = [...app.requires];

  while (stack.length) {
    const requiredId = stack.pop();
    if (visited.has(requiredId)) continue;
    visited.add(requiredId);

    const required = state.appMap.get(requiredId);
    if (!required) {
      console.warn(`apps.json: "${app.label}" requires unknown app "${requiredId}"`);
      continue;
    }
    if (!selected.has(requiredId)) {
      selected.add(requiredId);
      added.push(required);
    }
    stack.push(...required.requires);
  }

  return added;
}

function collectSelectedDependents(id) {
  const found = [];
  const affected = new Set([id]);
  let changed = true;

  while (changed) {
    changed = false;
    for (const app of state.apps) {
      if (app.locked || !state.selectedApps.has(app.id)) continue;
      if (affected.has(app.id)) continue;
      if (app.requires.some((requiredId) => affected.has(requiredId))) {
        found.push(app);
        affected.add(app.id);
        changed = true;
      }
    }
  }

  return found;
}

function findLockedDependents(id) {
  const found = [];
  const affected = new Set([id]);
  let changed = true;

  while (changed) {
    changed = false;
    for (const app of state.apps) {
      if (!app.locked || affected.has(app.id)) continue;
      if (app.requires.some((requiredId) => affected.has(requiredId))) {
        found.push(app);
        affected.add(app.id);
        changed = true;
      }
    }
  }

  return found;
}

function listLabels(apps) {
  const labels = apps.map((app) => app.label);
  if (labels.length <= 1) return labels[0] || "";
  if (labels.length === 2) return `${labels[0]} and ${labels[1]}`;
  if (labels.length <= 4) {
    return `${labels.slice(0, -1).join(", ")} and ${labels[labels.length - 1]}`;
  }
  return `${labels.slice(0, 3).join(", ")} and ${labels.length - 3} more`;
}

function setAppsNote(message, warning = false) {
  els.appsNote.textContent = message;
  els.appsNote.hidden = !message;
  els.appsNote.classList.toggle("is-warning", warning);
}

function getSelectedAppIds() {
  const ids = [];
  for (const app of state.apps) {
    if (app.locked || state.selectedApps.has(app.id)) ids.push(app.id);
  }
  return ids;
}

// ---------------------------------------------------------------------------
// Controls / status helpers
// ---------------------------------------------------------------------------

function syncControls() {
  const busy = state.running;
  const boardsReady = state.boardsReady && state.boards.length > 0;
  const fit = compatibility();
  const blocked =
    fit.chipMismatch || fit.flashTooSmall || (fit.oversize && !state.allowOversize);

  els.boardSelect.disabled = busy || !boardsReady;
  els.branchSelect.disabled = busy;
  els.buildBtn.disabled =
    busy || !boardsReady || !state.appsReady || !state.selectedBoard || blocked;
  updateSizeHint(fit);
  els.buildBtn.classList.toggle("is-busy", busy);
  els.buildBtn.setAttribute("aria-busy", busy ? "true" : "false");
  els.buildBtnLabel.textContent = busy ? "Building…" : "Build firmware";
  for (const button of els.presets.querySelectorAll("button")) {
    button.disabled = busy;
  }
  syncAppCheckboxes();
}

function updateSizeHint(fit) {
  const board = state.selectedBoard;
  const notes = [];
  let level = "";

  if (fit.chipMismatch) {
    notes.push(
      `Detected ${fit.detectedChip}, but ${board.chipFamily} is selected. Pick a ${fit.detectedChip} board.`
    );
    level = "error";
  } else if (fit.flashTooSmall) {
    notes.push(
      `This layout needs at least ${formatMB(board.flashRequired)} of flash, but the board reports ${formatMB(fit.detectedFlash)}.`
    );
    level = "error";
  }

  if (fit.estimate && fit.partition) {
    const pct = Math.round((fit.estimate / fit.partition) * 100);
    notes.push(
      `Estimated firmware ${formatMB(fit.estimate)} of ${formatMB(fit.partition)} app space (${pct}%).`
    );
    if (fit.oversize && level !== "error") level = "error";
    else if (pct > 90 && level === "") level = "warn";
  } else if (fit.estimate) {
    notes.push(`Estimated firmware ${formatMB(fit.estimate)}.`);
  }

  if (fit.detectedChip && !fit.chipMismatch) {
    notes.push(
      `Connected: ${fit.detectedChip}${fit.detectedFlash ? `, ${formatMB(fit.detectedFlash)} flash` : ""}.`
    );
  }

  els.sizeHint.hidden = notes.length === 0;
  els.sizeHint.textContent = notes.join(" ");
  els.sizeHint.classList.toggle("is-error", level === "error");
  els.sizeHint.classList.toggle("is-warn", level === "warn");
  els.oversizeWrap.hidden = !fit.oversize || Boolean(fit.chipMismatch || fit.flashTooSmall);
  if (!fit.oversize && state.allowOversize) {
    state.allowOversize = false;
    if (els.oversizeCheck) els.oversizeCheck.checked = false;
  }
}

function resetStatus() {
  state.phase = "idle";
  els.badge.textContent = "idle";
  els.badge.className = "badge badge-idle";
  els.statusTitle.textContent = PHASES.idle.title;
  els.statusDetail.textContent = PHASES.idle.detail;
  els.progress.dataset.phase = "idle";
  els.progressFill.style.width = "0%";
  els.progress.setAttribute("aria-valuenow", "0");
  els.statusError.hidden = true;
  els.statusError.textContent = "";
  els.runLink.hidden = true;
  els.runLink.removeAttribute("href");
  renderSteps(null);
}

function setPhase(phase, detail) {
  const def = PHASES[phase] || PHASES.idle;
  state.phase = phase;

  els.badge.textContent = phase;
  els.badge.className = `badge badge-${def.badge}`;
  els.statusTitle.textContent = def.title;
  els.statusDetail.textContent = detail || def.detail;
  els.progress.dataset.phase = phase;
  els.progressFill.style.width = `${def.percent}%`;
  els.progress.setAttribute("aria-valuenow", String(def.percent));
  els.statusError.hidden = true;
  els.statusError.textContent = "";
  renderSteps(def.step);
}

function renderSteps(currentStep, failed = false) {
  const index = STEP_ORDER.indexOf(currentStep);
  for (let i = 0; i < els.steps.length; i += 1) {
    const step = els.steps[i];
    step.classList.remove("is-active", "is-done", "is-failed");
    if (index === -1) continue;

    if (failed && i === index) {
      step.classList.add("is-failed");
    } else if (currentStep === "done" || i < index) {
      step.classList.add("is-done");
    } else if (i === index) {
      step.classList.add("is-active");
    }
  }
}

function startElapsedTimer() {
  if (state.elapsedTimer) clearInterval(state.elapsedTimer);
  state.elapsedTimer = window.setInterval(() => {
    if (state.running) updateElapsed();
  }, 1_000);
}

function updateElapsed() {
  const ms = state.startedAt ? Date.now() - state.startedAt : 0;
  els.elapsed.textContent = formatDuration(ms);
  els.elapsed.setAttribute(
    "datetime",
    `PT${Math.max(0, Math.floor(ms / 1_000))}S`
  );
}

function stopElapsedTimer() {
  if (state.elapsedTimer) {
    clearInterval(state.elapsedTimer);
    state.elapsedTimer = 0;
  }
  if (state.startedAt) updateElapsed();
}

function stopPolling() {
  if (state.pollTimer) {
    clearTimeout(state.pollTimer);
    state.pollTimer = 0;
  }
}

function stopBuildTimers() {
  stopPolling();
  stopElapsedTimer();
  if (state.timeoutTimer) {
    clearTimeout(state.timeoutTimer);
    state.timeoutTimer = 0;
  }
}

function startBuildUI(board) {
  cleanupUrls();
  stopBuildTimers();

  state.running = true;
  state.buildBoard = board;
  state.runId = null;
  state.lastStatus = "";
  state.networkFailures = 0;
  state.rateLimitRetries = 0;
  state.currentStep = "dispatching";
  state.startedAt = Date.now();

  els.result.hidden = true;
  els.statusError.hidden = true;
  els.statusError.textContent = "";
  els.runLink.hidden = true;
  els.runLink.removeAttribute("href");
  els.log.textContent = "";
  els.elapsed.textContent = "00:00";
  els.elapsed.setAttribute("datetime", "PT0S");

  syncControls();
  setPhase("dispatching", "Sending your configuration to the build service…");
  startElapsedTimer();

  state.timeoutTimer = window.setTimeout(() => {
    if (!state.running) return;
    failBuild(
      "Build timed out after 30 minutes. Check the GitHub Actions run for details.",
      {
        step: state.currentStep,
        title: "Build timed out",
        detail: "The builder stopped waiting after 30 minutes.",
      }
    );
  }, BUILD_TIMEOUT_MS);

  log(`Starting build for ${board.label} (${board.env}).`);
}

function failBuild(message, options = {}) {
  track("build_fail");
  const step = options.step || state.currentStep || "dispatching";

  stopBuildTimers();
  state.running = false;
  state.runToken += 1;
  syncControls();

  els.badge.textContent = "failed";
  els.badge.className = "badge badge-error";
  els.statusTitle.textContent = options.title || "Build failed";
  els.statusDetail.textContent =
    options.detail || "The firmware could not be built.";
  els.statusError.textContent = message;
  els.statusError.hidden = !message;
  els.progress.dataset.phase = "failed";
  renderSteps(step, true);
  log(message, "error");
}

function setFormError(message) {
  els.formError.textContent = message;
  els.formError.hidden = !message;
}

function clearFormErrors() {
  els.formError.textContent = "";
  els.formError.hidden = true;
  els.turnstileError.textContent = "";
  els.turnstileError.hidden = true;
}

function log(message, level = "info") {
  const now = new Date();
  const time = [now.getHours(), now.getMinutes(), now.getSeconds()]
    .map((part) => String(part).padStart(2, "0"))
    .join(":");
  const prefix =
    level === "error"
      ? "ERROR"
      : level === "warn"
      ? "WARN "
      : level === "success"
      ? " OK  "
      : "INFO ";

  els.log.textContent += `[${time}] ${prefix} ${message}\n`;
  if (els.log.textContent.length > 60_000) {
    els.log.textContent = els.log.textContent.slice(-50_000);
  }
  els.log.scrollTop = els.log.scrollHeight;
}

// ---------------------------------------------------------------------------
// Build submission
// ---------------------------------------------------------------------------

async function handleSubmit(event) {
  event.preventDefault();
  if (state.running) return;
  clearFormErrors();

  if (!state.boardsReady) {
    setFormError(
      "The board list is not available. Fix boards.json and reload the page."
    );
    return;
  }
  if (!state.selectedBoard) {
    setFormError("Choose a board first.");
    return;
  }
  if (!state.appsReady) {
    setFormError(
      "The app catalog is not available. Fix apps.json and reload the page."
    );
    return;
  }

  const siteKey = state.turnstileSiteKey;
  if (siteKey && !state.turnstileToken) {
    setFormError("Complete the Cloudflare verification before building.");
    showTurnstileError("Please complete the verification widget.");
    return;
  }

  // Final safety net: never submit a selection with unmet dependencies.
  for (const id of Array.from(state.selectedApps)) {
    addDependencies(id, state.selectedApps);
  }
  syncAppCheckboxes();

  const board = state.selectedBoard;
  const apps = getSelectedAppIds();
  const branch = els.branchSelect.value === "bruce-rf-custom" ? "bruce-rf-custom" : "main";
  const token = ++state.runToken;

  const payload = { board: board.env, apps, branch };
  if (state.allowOversize) payload.allowOversize = true;
  if (siteKey) payload.turnstileToken = state.turnstileToken;

  startBuildUI(board);
  log(`Apps: ${apps.join(", ") || "none"}.`);

  try {
    const res = await fetchWithTimeout(
      `${API_BASE}/build`,
      {
        method: "POST",
        headers: {
          "content-type": "application/json",
          accept: "application/json",
          ...(els.adminKey.value.trim()
            ? { "x-builder-key": els.adminKey.value.trim() }
            : {}),
        },
        body: JSON.stringify(payload),
      },
      REQUEST_TIMEOUT_MS
    );

    if (state.runToken !== token) return;

    if (res.status === 429) {
      const message = await readApiError(res);
      failBuild(rateLimitText(message, res), {
        step: "dispatching",
        title: "Build not started",
        detail: "The builder API is rate limiting requests.",
      });
      return;
    }

    if (!res.ok) {
      const message = await readApiError(res);
      failBuild(message, {
        step: "dispatching",
        title: "Could not start the build",
        detail: `The builder API returned HTTP ${res.status}.`,
      });
      return;
    }

    const data = await res.json().catch(() => null);
    if (state.runToken !== token) return;

    if (!data || typeof data !== "object") {
      failBuild("The builder API returned an empty response.", {
        step: "dispatching",
        title: "Could not start the build",
      });
      return;
    }
    if (data.error) {
      failBuild(
        typeof data.error === "string"
          ? data.error
          : "The builder API returned an error.",
        {
          step: "dispatching",
          title: "Could not start the build",
          detail: "The build service rejected the request.",
        }
      );
      return;
    }
    if (data.runId === undefined || data.runId === null || data.runId === "") {
      failBuild("The builder API did not return a runId.", {
        step: "dispatching",
        title: "Could not start the build",
      });
      return;
    }

    state.runId = String(data.runId);
    if (data.htmlUrl) setRunLink(data.htmlUrl);
    log(
      `Build accepted${data.requestId ? ` (request ${data.requestId})` : ""}. Run ID: ${
        state.runId
      }.`,
      "success"
    );

    state.currentStep = "queued";
    setPhase("queued", "Waiting for a GitHub Actions runner…");
    schedulePoll(POLL_INTERVAL_MS, state.runId, token);
  } catch (err) {
    if (state.runToken !== token) return;
    failBuild(describeError(err), {
      step: "dispatching",
      title: "Could not start the build",
      detail: "The builder API did not accept the request.",
    });
  } finally {
    if (siteKey) resetTurnstile();
  }
}

// ---------------------------------------------------------------------------
// Polling
// ---------------------------------------------------------------------------

function schedulePoll(delay, runId, token) {
  stopPolling();
  state.pollTimer = window.setTimeout(() => {
    state.pollTimer = 0;
    pollStatus(runId, token);
  }, delay);
}

async function pollStatus(runId, token) {
  if (state.runToken !== token || !state.running) return;

  try {
    const res = await fetchWithTimeout(
      `${API_BASE}/build/${encodeURIComponent(runId)}`,
      {
        method: "GET",
        headers: { accept: "application/json" },
        cache: "no-store",
      },
      REQUEST_TIMEOUT_MS
    );

    if (state.runToken !== token || !state.running) return;

    if (res.status === 429) {
      const message = await readApiError(res);
      state.rateLimitRetries += 1;
      if (state.rateLimitRetries > MAX_RATE_LIMIT_RETRIES) {
        failBuild(rateLimitText(message, res), {
          step: state.currentStep,
          title: "Build status unavailable",
          detail: "Polling stopped after repeated rate limits.",
        });
        return;
      }

      const delay = retryDelay(res, POLL_INTERVAL_MS * 3);
      const seconds = Math.max(1, Math.ceil(delay / 1_000));
      els.statusDetail.textContent = `Rate limited by the builder API. Retrying in ${seconds}s…`;
      log(`Rate limited while checking status. Retrying in ${seconds}s.`, "warn");
      schedulePoll(delay, runId, token);
      return;
    }

    state.rateLimitRetries = 0;

    if (!res.ok) {
      const message = await readApiError(res);
      if (res.status >= 500 || res.status === 408) {
        throw new Error(message);
      }
      failBuild(message, {
        step: state.currentStep,
        title: "Build status unavailable",
        detail: `The builder API returned HTTP ${res.status}.`,
      });
      return;
    }

    const data = await res.json().catch(() => null);
    if (state.runToken !== token || !state.running) return;
    if (!data || typeof data !== "object") {
      throw new Error("The status response was not valid JSON.");
    }

    state.networkFailures = 0;
    if (data.htmlUrl) setRunLink(data.htmlUrl);

    const status = String(data.status || "").toLowerCase();
    const conclusion = String(data.conclusion || "").toLowerCase();
    const statusKey = `${status}:${conclusion}`;
    if (statusKey !== state.lastStatus) {
      log(
        `Status: ${status || "unknown"}${
          data.conclusion ? ` (${data.conclusion})` : ""
        }.`
      );
      state.lastStatus = statusKey;
    }

    if (status === "queued") {
      state.currentStep = "queued";
      setPhase("queued", "Waiting for a GitHub Actions runner…");
      schedulePoll(POLL_INTERVAL_MS, runId, token);
      return;
    }

    if (status === "in_progress") {
      state.currentStep = "building";
      setPhase("in_progress", "Compiling firmware with your selected apps…");
      schedulePoll(POLL_INTERVAL_MS, runId, token);
      return;
    }

    if (status === "completed") {
      state.currentStep = "done";
      if (conclusion === "success") {
        await completeBuild(runId, token, data);
      } else {
        failBuild(
          `GitHub Actions finished with conclusion “${
            data.conclusion || "unknown"
          }”.`,
          {
            step: "done",
            title: "Build failed",
            detail: "No firmware was produced.",
          }
        );
      }
      return;
    }

    if (status === "failed" || status === "cancelled" || status === "timed_out") {
      failBuild(
        `The build reported status “${status}”${
          data.conclusion ? ` (${data.conclusion})` : ""
        }.`,
        {
          step: state.currentStep,
          title: "Build failed",
          detail: "The build did not complete.",
        }
      );
      return;
    }

    els.statusDetail.textContent = `GitHub status: ${
      status || "unknown"
    }. Waiting…`;
    schedulePoll(POLL_INTERVAL_MS, runId, token);
  } catch (err) {
    if (state.runToken !== token || !state.running) return;

    state.networkFailures += 1;
    if (state.networkFailures >= MAX_NETWORK_FAILURES) {
      failBuild(
        `Lost contact with the builder API after ${MAX_NETWORK_FAILURES} attempts: ${describeError(
          err
        )}`,
        {
          step: state.currentStep,
          title: "Connection lost",
          detail: "The build may still be running on GitHub Actions.",
        }
      );
      return;
    }

    const delay = Math.min(
      POLL_INTERVAL_MS * state.networkFailures,
      30_000
    );
    const seconds = Math.ceil(delay / 1_000);
    els.statusDetail.textContent = `Network problem: ${describeError(
      err
    )} Retrying in ${seconds}s…`;
    log(
      `Status check failed (${describeError(err)}). Retrying in ${seconds}s.`,
      "warn"
    );
    schedulePoll(delay, runId, token);
  }
}

async function completeBuild(runId, token, data) {
  stopBuildTimers();
  setPhase("completed", "Downloading the firmware artifact…");
  if (data && data.artifactId) log(`Artifact ID: ${data.artifactId}.`);
  log("Build completed successfully. Fetching the artifact…", "success");

  try {
    const artifact = await fetchArtifact(runId, token, state.buildBoard);
    if (!artifact || state.runToken !== token) return;

    showResult(artifact);
    setPhase(
      "completed",
      `Firmware ready: ${artifact.name} (${formatBytes(artifact.size)}).`
    );
    log(
      `Firmware ready: ${artifact.name} (${formatBytes(artifact.size)}).`,
      "success"
    );

    state.running = false;
    state.lastStatus = "";
    syncControls();
  } catch (err) {
    if (state.runToken !== token) return;
    failBuild(
      `The build succeeded, but the firmware artifact could not be downloaded: ${describeError(
        err
      )}`,
      {
        step: "done",
        title: "Artifact unavailable",
        detail: "The build finished, but the .bin could not be fetched.",
      }
    );
  }
}

// ---------------------------------------------------------------------------
// Artifact download + unzip
// ---------------------------------------------------------------------------

async function fetchArtifact(runId, token, board) {
  const url = `${API_BASE}/artifact/${encodeURIComponent(runId)}`;
  let lastError = null;

  for (let attempt = 0; attempt < ARTIFACT_RETRIES; attempt += 1) {
    if (state.runToken !== token) return null;

    if (attempt > 0) {
      const delay = POLL_INTERVAL_MS;
      els.statusDetail.textContent = `Artifact is not ready yet. Retrying in ${Math.ceil(
        delay / 1_000
      )}s…`;
      log("Artifact not ready yet; retrying…", "warn");
      await sleep(delay);
      if (state.runToken !== token) return null;
    }

    try {
      const res = await fetchWithTimeout(
        url,
        {
          method: "GET",
          headers: { accept: "application/zip" },
          cache: "no-store",
        },
        ARTIFACT_TIMEOUT_MS
      );

      if (state.runToken !== token) return null;

      if (res.status === 429) {
        const message = await readApiError(res);
        lastError = new Error(rateLimitText(message, res));
        continue;
      }

      if (res.status === 404 && attempt < ARTIFACT_RETRIES - 1) {
        lastError = new Error("Artifact not ready yet (HTTP 404).");
        continue;
      }

      if (!res.ok) throw new Error(await readApiError(res));

      const buffer = await res.arrayBuffer();
      if (!buffer.byteLength) throw new Error("The artifact ZIP was empty.");
      return await prepareArtifact(buffer, board);
    } catch (err) {
      lastError = err;
      if (attempt === ARTIFACT_RETRIES - 1) break;
    }
  }

  throw lastError || new Error("The firmware artifact could not be downloaded.");
}

function loadFflate() {
  if (window.fflate && typeof window.fflate.unzipSync === "function") {
    return Promise.resolve(window.fflate);
  }
  if (state.fflatePromise) return state.fflatePromise;

  state.fflatePromise = new Promise((resolve, reject) => {
    const script = document.createElement("script");
    script.src = FFLATE_URL;
    script.async = true;
    script.onload = () => {
      if (window.fflate && typeof window.fflate.unzipSync === "function") {
        resolve(window.fflate);
      } else {
        reject(new Error("The unzip library loaded but did not initialise."));
      }
    };
    script.onerror = () =>
      reject(new Error("Could not load the unzip library from the CDN."));
    document.head.append(script);
  });

  state.fflatePromise.catch(() => {
    state.fflatePromise = null;
  });

  return state.fflatePromise;
}

async function prepareArtifact(buffer, board) {
  const fflate = await loadFflate();

  let files;
  try {
    files = fflate.unzipSync(new Uint8Array(buffer));
  } catch (err) {
    throw new Error("The downloaded artifact is not a valid ZIP file.");
  }

  const binNames = Object.keys(files).filter(
    (name) => /\.bin$/i.test(name) && files[name] && files[name].length > 0
  );
  if (!binNames.length) {
    throw new Error("The ZIP did not contain a .bin firmware file.");
  }

  const binName = pickBin(binNames);
  const bytes = files[binName];
  const blob = new Blob([bytes], { type: "application/octet-stream" });
  const envName =
    (state.buildBoard && state.buildBoard.env) ||
    (board && board.env) ||
    "";
  const baseName = binName.split("/").pop() || "firmware.bin";
  const prettyName =
    /^(firmware|app|project)\.bin$/i.test(baseName) && envName
      ? `Bruce-${envName}.bin`
      : baseName;
  const downloadName = prettyName.replace(/[^\w.\-]+/g, "_");

  cleanupUrls();
  const binUrl = URL.createObjectURL(blob);
  state.binUrl = binUrl;

  const chipFamily =
    board && typeof board.chipFamily === "string" ? board.chipFamily : "";
  let manifestUrl = "";
  if (chipFamily) {
    const manifest = {
      name: "Bruce custom firmware",
      builds: [
        {
          chipFamily,
          parts: [{ path: binUrl, offset: 0 }],
        },
      ],
    };
    manifestUrl = URL.createObjectURL(
      new Blob([JSON.stringify(manifest)], { type: "application/json" })
    );
    state.manifestUrl = manifestUrl;
  }

  const infoName = Object.keys(files).find((name) =>
    /(^|\/)build-info\.json$/i.test(name)
  );
  if (infoName) {
    try {
      const info = JSON.parse(new TextDecoder().decode(files[infoName]));
      if (info && typeof info === "object") {
        const parts = [info.board, info.branch, info.version, info.commit]
          .filter((value) => typeof value === "string" && value.trim())
          .map((value) => value.trim());
        if (parts.length) log(`Build info: ${parts.join(" · ")}.`);
      }
    } catch (err) {
      log("build-info.json was present but could not be parsed.", "warn");
    }
  }

  return {
    name: downloadName,
    size: bytes.length,
    binUrl,
    manifestUrl,
    chipFamily,
  };
}

function pickBin(names) {
  const score = (name) => {
    const base = name.split("/").pop() || name;
    let value = 0;
    if (/factory/i.test(base)) value += 4;
    if (/bruce-/i.test(base)) value += 2;
    if (/(app|ota)/i.test(base)) value -= 1;
    return value;
  };

  return names
    .map((name, index) => ({ name, index, value: score(name) }))
    .sort((a, b) => b.value - a.value || a.index - b.index)[0].name;
}

function showResult(artifact) {
  track("build_success");
  els.fileName.textContent = artifact.name;
  els.fileSize.textContent = formatBytes(artifact.size);
  els.downloadLink.href = artifact.binUrl;
  els.downloadLink.download = artifact.name;
  els.result.hidden = false;

  const serialSupported = "serial" in navigator && window.isSecureContext;
  const installerReady = Boolean(
    window.customElements && customElements.get("esp-web-install-button")
  );

  if (artifact.chipFamily && serialSupported && installerReady) {
    els.installButton.setAttribute("manifest", artifact.manifestUrl);
    els.installButton.hidden = false;
    els.installNote.hidden = true;
    log("USB install is ready — connect the board and click Install.", "success");
  } else {
    els.installButton.hidden = true;
    els.installNote.hidden = false;

    if (!artifact.chipFamily) {
      els.installNote.textContent =
        "In-browser flashing is unavailable because boards.json does not declare a chipFamily for this board. Download the .bin and flash it with esptool instead.";
    } else if (!serialSupported) {
      els.installNote.textContent =
        "This browser does not support Web Serial. USB flashing requires HTTPS and desktop Chrome or Edge. Use the Download .bin button instead.";
    } else {
      els.installNote.textContent =
        "The ESP Web Tools installer did not load. You can still download the .bin and flash it with esptool.";
    }
    log("Web Serial install is not available here; use the .bin download.", "warn");
  }

  // The flash block now sits inside the status card, so bring it into view and
  // put focus on the install control as soon as the firmware is ready.
  els.result.scrollIntoView({ behavior: "smooth", block: "center" });
  if (!els.installButton.hidden) {
    els.installButton.setAttribute("tabindex", "0");
    setTimeout(() => {
      try {
        els.installButton.focus({ preventScroll: true });
      } catch {
        /* focus is best-effort */
      }
    }, 250);
  }
}

function cleanupUrls() {
  if (state.binUrl) {
    URL.revokeObjectURL(state.binUrl);
    state.binUrl = "";
  }
  if (state.manifestUrl) {
    URL.revokeObjectURL(state.manifestUrl);
    state.manifestUrl = "";
  }
  els.downloadLink.removeAttribute("href");
  els.installButton.removeAttribute("manifest");
  els.installButton.hidden = true;
  els.installNote.hidden = true;
}

// ---------------------------------------------------------------------------
// Turnstile
// ---------------------------------------------------------------------------

function getTurnstileSiteKey() {
  const configured =
    typeof TURNSTILE_SITE_KEY === "string" ? TURNSTILE_SITE_KEY.trim() : "";
  if (configured) return configured;
  return typeof window.TURNSTILE_SITE_KEY === "string"
    ? window.TURNSTILE_SITE_KEY.trim()
    : "";
}

function initTurnstile() {
  state.turnstileSiteKey = getTurnstileSiteKey();
  if (!state.turnstileSiteKey) {
    els.turnstileContainer.hidden = true;
    els.turnstileError.hidden = true;
    return;
  }

  els.turnstileContainer.hidden = false;

  if (window.turnstile && typeof window.turnstile.render === "function") {
    renderTurnstile();
    return;
  }

  const script = document.createElement("script");
  script.src = TURNSTILE_SCRIPT_URL;
  script.async = true;
  script.defer = true;
  script.onload = () => renderTurnstile();
  script.onerror = () =>
    showTurnstileError(
      "The Cloudflare verification widget could not load. Check your connection and reload the page."
    );
  document.head.append(script);
}

function renderTurnstile() {
  if (!window.turnstile || !state.turnstileSiteKey) return;
  try {
    state.turnstileWidgetId = window.turnstile.render(els.turnstileContainer, {
      sitekey: state.turnstileSiteKey,
      theme: "dark",
      callback: (token) => {
        state.turnstileToken = token || "";
        els.turnstileError.hidden = true;
      },
      "expired-callback": () => {
        state.turnstileToken = "";
      },
      "error-callback": () => {
        state.turnstileToken = "";
        showTurnstileError("Cloudflare verification failed. Please try again.");
      },
    });
  } catch (err) {
    showTurnstileError(
      `Could not start Cloudflare Turnstile: ${describeError(err)}`
    );
  }
}

function resetTurnstile() {
  state.turnstileToken = "";
  if (
    state.turnstileWidgetId !== null &&
    window.turnstile &&
    typeof window.turnstile.reset === "function"
  ) {
    try {
      window.turnstile.reset(state.turnstileWidgetId);
    } catch (err) {
      // The widget may already be gone; nothing to do.
    }
  }
}

function showTurnstileError(message) {
  els.turnstileError.textContent = message;
  els.turnstileError.hidden = false;
}

// ---------------------------------------------------------------------------
// Networking + formatting helpers
// ---------------------------------------------------------------------------

async function fetchWithTimeout(url, options, timeoutMs) {
  const controller = new AbortController();
  const timer = window.setTimeout(() => controller.abort(), timeoutMs);
  try {
    return await fetch(url, { ...options, signal: controller.signal });
  } finally {
    clearTimeout(timer);
  }
}

async function readApiError(res) {
  const fallback = `Request failed (HTTP ${res.status}).`;
  const type = res.headers.get("content-type") || "";

  try {
    if (type.includes("application/json")) {
      const data = await res.json();
      if (data && typeof data.message === "string" && data.message.trim()) {
        return data.message.trim();
      }
      if (data && typeof data.error === "string" && data.error.trim()) {
        return data.error.trim();
      }
      if (
        data &&
        data.error &&
        typeof data.error === "object" &&
        typeof data.error.message === "string" &&
        data.error.message.trim()
      ) {
        return data.error.message.trim();
      }
      return fallback;
    }
    const text = (await res.text()).trim();
    return text ? text.slice(0, 400) : fallback;
  } catch (err) {
    return fallback;
  }
}

function retryDelay(res, fallbackMs) {
  const header = res.headers.get("retry-after");
  if (header) {
    const seconds = Number(header);
    if (Number.isFinite(seconds) && seconds > 0) {
      return Math.min(seconds * 1_000, 120_000);
    }
    const date = Date.parse(header);
    if (!Number.isNaN(date)) {
      return Math.min(Math.max(date - Date.now(), 1_000), 120_000);
    }
  }
  return fallbackMs;
}

function rateLimitText(message, res) {
  const base =
    message && !/^request failed/i.test(message)
      ? message
      : "The builder API is rate limiting requests.";
  // The Worker's quota message already says when to retry (e.g. after 00:00
  // UTC), so do not append a shorter, misleading countdown.
  if (/try again|retry/i.test(base)) return base;
  const delay = retryDelay(res, 0);
  if (!delay) return `${base} Please wait a moment and try again.`;
  const seconds = Math.max(1, Math.ceil(delay / 1_000));
  return `${base} Try again in about ${seconds} second${
    seconds === 1 ? "" : "s"
  }.`;
}

function describeError(err) {
  if (!err) return "Unknown error.";
  if (err.name === "AbortError") return "The request timed out.";
  if (err instanceof TypeError) {
    return "Could not reach the builder API. Check your connection.";
  }
  return err.message || String(err);
}

function setRunLink(url) {
  try {
    const parsed = new URL(url, window.location.href);
    if (parsed.protocol !== "https:" && parsed.protocol !== "http:") return;
    els.runLink.href = parsed.href;
    els.runLink.hidden = false;
  } catch (err) {
    // Ignore malformed URLs from the API.
  }
}

function formatDuration(ms) {
  const total = Math.max(0, Math.floor(ms / 1_000));
  const hours = Math.floor(total / 3_600);
  const minutes = Math.floor((total % 3_600) / 60);
  const seconds = total % 60;
  const mm = String(minutes).padStart(2, "0");
  const ss = String(seconds).padStart(2, "0");
  return hours > 0 ? `${hours}:${mm}:${ss}` : `${mm}:${ss}`;
}

function formatBytes(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "—";
  if (bytes < 1_024) return `${bytes} B`;
  const units = ["KB", "MB", "GB"];
  let value = bytes / 1_024;
  let unit = 0;
  while (value >= 1_024 && unit < units.length - 1) {
    value /= 1_024;
    unit += 1;
  }
  return `${value.toFixed(value >= 10 ? 1 : 2)} ${units[unit]}`;
}

function sleep(ms) {
  return new Promise((resolve) => window.setTimeout(resolve, ms));
}
