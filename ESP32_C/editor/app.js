"use strict";

// ---------------------------------------------------------------------------
// CONSTANTES ET VALEURS FACTORY DEFAULT
// ---------------------------------------------------------------------------
const PRESETS_COUNT = 8;
const FACTORY_BANK_ID = "factory_default";
const COPIED_PRESET_STORAGE_KEY = "synth_esp32_copied_preset";
const LOCAL_SERVER_BASES =
  window.location.protocol === "http:" || window.location.protocol === "https:"
    ? ["", "http://127.0.0.1:8080"]
    : ["http://127.0.0.1:8080"];

const WAVE_ENUM_NAMES = ["WAVE_SQUARE", "WAVE_SAW", "WAVE_SINE", "WAVE_TRIANGLE"];
const FILTER_ENUM_NAMES = [
  "FILTER_TYPE_LOWPASS",
  "FILTER_TYPE_BANDPASS",
  "FILTER_TYPE_HIGHPASS",
  "FILTER_TYPE_ACID",
];
const MOD_ENUM_NAMES = [
  "MOD_TYPE_NONE",
  "MOD_TYPE_VIBRATO",
  "MOD_TYPE_CHORUS",
  "MOD_TYPE_TREMOLO",
];

const FACTORY_DEFAULTS = [
  {
    name: "Synth", num_voices: 1,
    osc1_wave: 0, osc1_octave: 0, osc1_level: 1.0,
    osc2_wave: 0, osc2_octave: 0, osc2_detune_cents: 0.0, osc2_level: 0.0,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 15.0, attack_ms: 2.0, decay_ms: 2.0, sustain_level: 1.0, release_ms: 5.0,
    filter_enabled: false, filter_type: 0, filter_cutoff_hz: 10000.0, filter_resonance: 0.0, filter_contour: 0.0,
    mod_type: 0, vib_rate_hz: 3.0, vib_depth_semitones: 0.0, trem_rate_hz: 2.0, trem_depth: 0.0,
    master_volume: 0.55,
  },
  {
    name: "Dual Lead", num_voices: 1,
    osc1_wave: 1, osc1_octave: 0, osc1_level: 0.65,
    osc2_wave: 1, osc2_octave: 0, osc2_detune_cents: 8.0, osc2_level: 0.55,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 35.0, attack_ms: 25.0, decay_ms: 20.0, sustain_level: 1.0, release_ms: 350.0,
    filter_enabled: false, filter_type: 0, filter_cutoff_hz: 10000.0, filter_resonance: 0.0, filter_contour: 0.0,
    mod_type: 1, vib_rate_hz: 5.0, vib_depth_semitones: 0.25, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.55,
  },
  {
    name: "MG-1 Bell", num_voices: 1,
    osc1_wave: 0, osc1_octave: 0, osc1_level: 0.55,
    osc2_wave: 1, osc2_octave: 1, osc2_detune_cents: 0.0, osc2_level: 0.55,
    noise_level: 0.1, ring_mod_level: 0.55,
    glide_ms: 0.0, attack_ms: 5.0, decay_ms: 120.0, sustain_level: 0.85, release_ms: 300.0,
    filter_enabled: true, filter_type: 0, filter_cutoff_hz: 4000.0, filter_resonance: 0.2, filter_contour: 0.3,
    mod_type: 1, vib_rate_hz: 4.0, vib_depth_semitones: 0.15, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.55,
  },
  {
    name: "Acid Wah", num_voices: 1,
    osc1_wave: 1, osc1_octave: 0, osc1_level: 0.7,
    osc2_wave: 0, osc2_octave: -1, osc2_detune_cents: 0.0, osc2_level: 0.35,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 25.0, attack_ms: 10.0, decay_ms: 150.0, sustain_level: 0.8, release_ms: 200.0,
    filter_enabled: true, filter_type: 1, filter_cutoff_hz: 350.0, filter_resonance: 0.65, filter_contour: 0.8,
    mod_type: 0, vib_rate_hz: 0.0, vib_depth_semitones: 0.0, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.55,
  },
  {
    name: "Sub Bass", num_voices: 1,
    osc1_wave: 2, osc1_octave: 0, osc1_level: 0.7,
    osc2_wave: 3, osc2_octave: -1, osc2_detune_cents: 0.0, osc2_level: 0.5,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 8.0, attack_ms: 3.0, decay_ms: 10.0, sustain_level: 1.0, release_ms: 200.0,
    filter_enabled: true, filter_type: 0, filter_cutoff_hz: 1600.0, filter_resonance: 0.2, filter_contour: 0.0,
    mod_type: 0, vib_rate_hz: 0.0, vib_depth_semitones: 0.0, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.65,
  },
  {
    name: "Warm Pad", num_voices: 4,
    osc1_wave: 1, osc1_octave: 0, osc1_level: 0.6,
    osc2_wave: 1, osc2_octave: 1, osc2_detune_cents: 5.0, osc2_level: 0.4,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 0.0, attack_ms: 120.0, decay_ms: 50.0, sustain_level: 0.9, release_ms: 800.0,
    filter_enabled: true, filter_type: 0, filter_cutoff_hz: 1100.0, filter_resonance: 0.15, filter_contour: 0.25,
    mod_type: 2, vib_rate_hz: 2.5, vib_depth_semitones: 0.2, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.45,
  },
  {
    name: "Tremolo Poly", num_voices: 4,
    osc1_wave: 0, osc1_octave: 0, osc1_level: 0.7,
    osc2_wave: 0, osc2_octave: 0, osc2_detune_cents: 0.0, osc2_level: 0.0,
    noise_level: 0.15, ring_mod_level: 0.15,
    glide_ms: 0.0, attack_ms: 5.0, decay_ms: 10.0, sustain_level: 1.0, release_ms: 200.0,
    filter_enabled: true, filter_type: 1, filter_cutoff_hz: 1400.0, filter_resonance: 0.4, filter_contour: 0.4,
    mod_type: 3, vib_rate_hz: 0.0, vib_depth_semitones: 0.0, trem_rate_hz: 6.0, trem_depth: 0.65,
    master_volume: 0.5,
  },
  {
    name: "Space Flute", num_voices: 1,
    osc1_wave: 3, osc1_octave: 0, osc1_level: 0.65,
    osc2_wave: 2, osc2_octave: 1, osc2_detune_cents: 0.0, osc2_level: 0.4,
    noise_level: 0.0, ring_mod_level: 0.0,
    glide_ms: 45.0, attack_ms: 60.0, decay_ms: 20.0, sustain_level: 1.0, release_ms: 450.0,
    filter_enabled: true, filter_type: 2, filter_cutoff_hz: 220.0, filter_resonance: 0.25, filter_contour: 0.1,
    mod_type: 1, vib_rate_hz: 5.5, vib_depth_semitones: 0.3, trem_rate_hz: 0.0, trem_depth: 0.0,
    master_volume: 0.55,
  },
];

// ---------------------------------------------------------------------------
// ÉTAT DE L'APPLICATION
// ---------------------------------------------------------------------------
const state = {
  banks: [
    {
      id: FACTORY_BANK_ID,
      name: "Factory Default",
      readonly: true,
      presets: FACTORY_DEFAULTS.map((p) => ({ ...p })),
    },
  ],
  selectedBankId: FACTORY_BANK_ID,
  compiledBankId: FACTORY_BANK_ID,
  serverAvailable: false,
  presets: FACTORY_DEFAULTS.map((p) => ({ ...p })),
  dirtySlots: new Array(PRESETS_COUNT).fill(false),
  activeSlot: 0,
  octave: 3,
  pcAudioEnabled: true,
  usbConnected: false,
  copiedPreset: null,
};

const localSynth = new window.LocalWebAudioSynth();

let dragFromSlot = null;
let deleteConfirmBankId = null;
let deleteConfirmTimer = null;
let resolvedServerBase = null;

// État connexion USB série (Web Serial API)
let serialPort = null;
let serialWriter = null;
let serialTxChain = Promise.resolve();
let serialSyncTimer = null;
const pendingSerialParams = {
  slot: null,
  fields: {},
  timerId: null,
};

const SERIAL_PARAM_KEYS = [
  "num_voices",
  "osc1_wave",
  "osc1_octave",
  "osc1_level",
  "osc2_wave",
  "osc2_octave",
  "osc2_detune_cents",
  "osc2_level",
  "noise_level",
  "ring_mod_level",
  "glide_ms",
  "attack_ms",
  "decay_ms",
  "sustain_level",
  "release_ms",
  "filter_enabled",
  "filter_type",
  "filter_cutoff_hz",
  "filter_contour",
  "mod_type",
  "vib_rate_hz",
  "vib_depth_semitones",
  "trem_rate_hz",
  "trem_depth",
  "master_volume",
];

// ---------------------------------------------------------------------------
// RÉFÉRENCES DOM
// ---------------------------------------------------------------------------
const $ = (id) => document.getElementById(id);

const els = {
  statusDot: $("statusDot"),
  statusText: $("statusText"),
  btnConnect: $("btnConnect"),
  bankSelect: $("bankSelect"),
  bankStatusPill: $("bankStatusPill"),
  btnNewBank: $("btnNewBank"),
  btnRenameBank: $("btnRenameBank"),
  btnDeleteBank: $("btnDeleteBank"),
  btnCompileBank: $("btnCompileBank"),
  presetBank: $("presetBank"),
  activeSlotBadge: $("activeSlotBadge"),
  presetName: $("presetName"),
  voiceModeGroup: $("voiceModeGroup"),
  btnCopyPreset: $("btnCopyPreset"),
  btnPastePreset: $("btnPastePreset"),
  btnResetSlot: $("btnResetSlot"),
  btnResetAll: $("btnResetAll"),
  osc1WaveGroup: $("osc1WaveGroup"),
  osc1Octave: $("osc1Octave"),
  osc1Level: $("osc1Level"),
  osc2WaveGroup: $("osc2WaveGroup"),
  osc2Octave: $("osc2Octave"),
  osc2Detune: $("osc2Detune"),
  osc2Level: $("osc2Level"),
  noiseLevel: $("noiseLevel"),
  ringModLevel: $("ringModLevel"),
  glideRow: $("glideRow"),
  glideMs: $("glideMs"),
  masterVolume: $("masterVolume"),
  attackMs: $("attackMs"),
  decayMs: $("decayMs"),
  releaseMs: $("releaseMs"),
  adsrFill: $("adsrFill"),
  adsrLine: $("adsrLine"),
  filterEnabled: $("filterEnabled"),
  filterControls: $("filterControls"),
  filterTypeGroup: $("filterTypeGroup"),
  filterCutoff: $("filterCutoff"),
  filterContour: $("filterContour"),
  modTypeGroup: $("modTypeGroup"),
  vibGroup: $("vibGroup"),
  vibRate: $("vibRate"),
  vibDepth: $("vibDepth"),
  tremGroup: $("tremGroup"),
  tremRate: $("tremRate"),
  tremDepth: $("tremDepth"),
  btnPcAudio: $("btnPcAudio"),
  octaveGroup: $("octaveGroup"),
  pianoKeys: $("pianoKeys"),
  toast: $("toast"),
};

// ---------------------------------------------------------------------------
// OUTILS
// ---------------------------------------------------------------------------
function logToVal(pos, minVal, maxVal) {
  return minVal * Math.pow(maxVal / minVal, pos / 1000);
}

function valToLog(val, minVal, maxVal) {
  const clamped = Math.max(minVal, Math.min(maxVal, val));
  return Math.round(1000 * (Math.log(clamped / minVal) / Math.log(maxVal / minVal)));
}

function showToast(msg) {
  els.toast.textContent = msg;
  els.toast.classList.remove("hidden");
  clearTimeout(showToast.timer);
  showToast.timer = setTimeout(() => {
    els.toast.classList.add("hidden");
  }, 2600);
}

function getSelectedBank() {
  return state.banks.find((b) => b.id === state.selectedBankId) || state.banks[0];
}

function getFactoryPresetsCopy() {
  const factoryBank = state.banks.find((b) => b.id === FACTORY_BANK_ID);
  if (factoryBank && Array.isArray(factoryBank.presets) && factoryBank.presets.length === PRESETS_COUNT) {
    return factoryBank.presets.map((p) => ({ ...p }));
  }
  return FACTORY_DEFAULTS.map((p) => ({ ...p }));
}

function updateTopStatus() {
  els.statusDot.classList.toggle("connected", state.usbConnected || state.serverAvailable);
  els.btnConnect.classList.toggle("connected", state.usbConnected);
  els.btnConnect.textContent = state.usbConnected ? "Déconnecter" : "Connecter";

  if (state.usbConnected) {
    els.statusText.textContent = state.pcAudioEnabled
      ? "Synthé connecté (USB) · Son PC actif"
      : "Synthé connecté (USB)";
  } else {
    els.statusText.textContent = state.pcAudioEnabled ? "Audio PC actif" : "Audio PC coupé";
  }
}

// ---------------------------------------------------------------------------
// CONNEXION USB SÉRIE TEMPS RÉEL (commandes texte simples vers serial_ctrl.c)
// ---------------------------------------------------------------------------
function sendSerialLines(text) {
  if (!state.usbConnected || !serialWriter) return;
  const encoded = new TextEncoder().encode(text);
  serialTxChain = serialTxChain
    .then(() => {
      if (state.usbConnected && serialWriter) {
        return serialWriter.write(encoded);
      }
    })
    .catch(() => {
      disconnectSerial();
    });
}

function sendSerialCmd(line) {
  sendSerialLines(line + "\n");
}

function flushSerialParams() {
  if (pendingSerialParams.timerId !== null) {
    clearTimeout(pendingSerialParams.timerId);
    pendingSerialParams.timerId = null;
  }
  if (pendingSerialParams.slot === null) return;

  const entries = Object.entries(pendingSerialParams.fields);
  const slot = pendingSerialParams.slot;
  pendingSerialParams.fields = {};
  pendingSerialParams.slot = null;
  if (entries.length === 0) return;

  let batch = "";
  for (const [key, val] of entries) {
    const numVal = typeof val === "boolean" ? (val ? 1 : 0) : Number(val);
    if (!Number.isNaN(numVal)) {
      batch += `PARAM ${slot} ${key} ${numVal}\n`;
    }
  }
  if (batch) sendSerialLines(batch);
}

function queueSerialParam(slot, field, value) {
  if (!state.usbConnected || !SERIAL_PARAM_KEYS.includes(field)) return;

  if (pendingSerialParams.slot !== null && pendingSerialParams.slot !== slot) {
    flushSerialParams();
  }
  pendingSerialParams.slot = slot;
  pendingSerialParams.fields[field] = value;

  if (pendingSerialParams.timerId === null) {
    pendingSerialParams.timerId = setTimeout(flushSerialParams, 25);
  }
}

function pushPresetToEsp32(slot) {
  if (!state.usbConnected) return;
  flushSerialParams();
  const p = state.presets[slot];
  if (!p) return;

  let batch = "";
  for (const key of SERIAL_PARAM_KEYS) {
    const val = p[key];
    const numVal = typeof val === "boolean" ? (val ? 1 : 0) : Number(val);
    if (!Number.isNaN(numVal)) {
      batch += `PARAM ${slot} ${key} ${numVal}\n`;
    }
  }
  batch += `SELECT ${slot}\n`;
  batch += `OCTAVE ${state.octave}\n`;
  sendSerialLines(batch);
}

async function connectSerial() {
  if (!("serial" in navigator)) {
    showToast("Web Serial requis : ouvre dans Chrome ou Edge pour connecter le synthé");
    return;
  }

  try {
    serialPort = await navigator.serial.requestPort();
    await serialPort.open({ baudRate: 115200 });
    serialWriter = serialPort.writable.getWriter();

    state.usbConnected = true;
    setPcAudioEnabled(false);
    updateTopStatus();

    // Envoie le preset actif tout de suite, puis relance après 1,1 s si l'ESP32 a redémarré
    pushPresetToEsp32(state.activeSlot);
    clearTimeout(serialSyncTimer);
    serialSyncTimer = setTimeout(() => {
      if (state.usbConnected) pushPresetToEsp32(state.activeSlot);
    }, 1100);

    showToast("Synthé connecté en USB");
  } catch (err) {
    if (err.name !== "NotFoundError") {
      showToast(`Connexion impossible : ${err.message}`);
    }
  }
}

async function disconnectSerial() {
  clearTimeout(serialSyncTimer);
  flushSerialParams();

  const writer = serialWriter;
  const port = serialPort;
  serialWriter = null;
  serialPort = null;
  state.usbConnected = false;

  if (writer) {
    try {
      writer.releaseLock();
    } catch (_e) {
      // Ignoré
    }
  }
  if (port) {
    try {
      await port.close();
    } catch (_e) {
      // Ignoré
    }
  }

  setPcAudioEnabled(true);
  updateTopStatus();
  showToast("Synthé déconnecté");
}

function setPcAudioEnabled(enabled) {
  state.pcAudioEnabled = Boolean(enabled);
  localSynth.setEnabled(state.pcAudioEnabled);
  els.btnPcAudio.textContent = state.pcAudioEnabled ? "Son : ON" : "Son : OFF";
  els.btnPcAudio.classList.toggle("btn-audio-on", state.pcAudioEnabled);
  els.btnPcAudio.classList.toggle("btn-audio-off", !state.pcAudioEnabled);
  updateTopStatus();
}

function updateField(field, value) {
  const slot = state.activeSlot;
  const wasSlotDirty = state.dirtySlots[slot];
  const wasAnyDirty = state.dirtySlots.some(Boolean);

  state.presets[slot][field] = value;
  state.dirtySlots[slot] = true;
  localSynth.updatePreset(state.presets[slot]);
  queueSerialParam(slot, field, value);

  // Met à jour uniquement l'élément modifié sans reconstruire tout le DOM à chaque pixel
  const slotBtn = els.presetBank.children[slot];
  if (slotBtn) {
    if (field === "name") {
      const nameEl = slotBtn.querySelector(".preset-slot-name");
      if (nameEl) nameEl.textContent = value;
    } else if (field === "num_voices") {
      const badgeEl = slotBtn.querySelector(".preset-slot-top span");
      if (badgeEl) badgeEl.textContent = `P${slot} · ${value > 1 ? "POLY" : "MONO"}`;
    }
    if (!wasSlotDirty) {
      const topEl = slotBtn.querySelector(".preset-slot-top");
      if (topEl && !topEl.querySelector(".dirty-dot")) {
        const dot = document.createElement("span");
        dot.className = "dirty-dot";
        dot.title = "Modifié (non sauvegardé)";
        topEl.appendChild(dot);
      }
    }
  }

  if (!wasAnyDirty) {
    renderBankBar();
  }
}

// ---------------------------------------------------------------------------
// API DU SERVEUR LOCAL (editor/server.py)
// ---------------------------------------------------------------------------
async function apiRequest(path, method = "GET", bodyObj = null) {
  const bases =
    resolvedServerBase !== null
      ? [resolvedServerBase, ...LOCAL_SERVER_BASES.filter((b) => b !== resolvedServerBase)]
      : LOCAL_SERVER_BASES;

  for (const base of bases) {
    try {
      const opts = { method, cache: "no-store" };
      if (bodyObj !== null) {
        opts.headers = { "Content-Type": "application/json" };
        opts.body = JSON.stringify(bodyObj);
      }
      const resp = await fetch(`${base}${path}`, opts);
      const ctype = resp.headers.get("content-type") || "";
      if (!ctype.includes("application/json")) continue;
      const json = await resp.json();
      if (json && typeof json.ok === "boolean") {
        resolvedServerBase = base;
        state.serverAvailable = true;
        updateTopStatus();
        return { status: resp.status, data: json };
      }
    } catch (_err) {
      // Serveur local absent sur cette base
    }
  }
  resolvedServerBase = null;
  state.serverAvailable = false;
  updateTopStatus();
  renderBankBar();
  return null;
}

function applyBanksPayload(data, selectBankId = null) {
  if (!data || !Array.isArray(data.banks) || data.banks.length === 0) return;

  state.banks = data.banks.map((b) => ({
    ...b,
    presets: b.presets.map((p, i) => ({ ...FACTORY_DEFAULTS[i], ...p })),
  }));
  state.compiledBankId = data.compiled_bank || FACTORY_BANK_ID;

  const targetId = selectBankId || data.active_bank || state.selectedBankId;
  const found = state.banks.find((b) => b.id === targetId) || state.banks[0];
  state.selectedBankId = found.id;
  state.presets = found.presets.map((p) => ({ ...p }));
  state.dirtySlots.fill(false);

  localSynth.loadPreset(state.presets[state.activeSlot]);
  pushPresetToEsp32(state.activeSlot);
  renderAll();
}

// ---------------------------------------------------------------------------
// EXPORT CODE C (presse-papiers)
// ---------------------------------------------------------------------------
function fmtFloat(val, decimals = 2) {
  let s = Number(val).toFixed(decimals);
  s = s.replace(/(\.\d*?[1-9])0+$/, "$1").replace(/\.0+$/, ".0");
  return `${s}f`;
}

function escapeCString(str) {
  return String(str).replace(/\\/g, "\\\\").replace(/"/g, '\\"').slice(0, 23);
}

function generateFactoryPresetsCBlock() {
  const bank = getSelectedBank();
  const bankId = bank ? bank.id : FACTORY_BANK_ID;
  const bankName = bank ? bank.name : "Factory Default";
  const lines = [
    "// BEGIN_FACTORY_PRESETS",
    `#define PRESETS_BANK_ID "${escapeCString(bankId)}"`,
    `#define PRESETS_BANK_NAME "${escapeCString(bankName)}"`,
    "#define PRESETS_BANK_HASH 0x00000001UL",
    "",
    "static const preset_t FACTORY_PRESETS[PRESETS_COUNT] = {",
  ];

  state.presets.forEach((p, idx) => {
    const modeLabel = p.num_voices > 1 ? `poly ${p.num_voices} voix` : "mono";
    lines.push(`    // ${idx} : ${p.name} (${modeLabel})`);
    lines.push("    {");
    lines.push(`        .name = "${escapeCString(p.name)}",`);
    lines.push(`        .num_voices = ${p.num_voices > 1 ? 4 : 1},`);
    lines.push(
      `        .osc1_wave = ${WAVE_ENUM_NAMES[p.osc1_wave] || "WAVE_SQUARE"}, ` +
      `.osc1_octave = ${p.osc1_octave}, .osc1_level = ${fmtFloat(p.osc1_level, 2)},`
    );
    lines.push(
      `        .osc2_wave = ${WAVE_ENUM_NAMES[p.osc2_wave] || "WAVE_SQUARE"}, ` +
      `.osc2_octave = ${p.osc2_octave}, .osc2_detune_cents = ${fmtFloat(p.osc2_detune_cents, 1)}, ` +
      `.osc2_level = ${fmtFloat(p.osc2_level, 2)},`
    );
    lines.push(
      `        .noise_level = ${fmtFloat(p.noise_level, 2)}, ` +
      `.ring_mod_level = ${fmtFloat(p.ring_mod_level, 2)},`
    );
    lines.push(`        .glide_ms = ${fmtFloat(p.glide_ms, 1)},`);
    lines.push(
      `        .attack_ms = ${fmtFloat(p.attack_ms, 1)}, .decay_ms = ${fmtFloat(p.decay_ms, 1)}, ` +
      `.sustain_level = ${fmtFloat(p.sustain_level, 2)}, .release_ms = ${fmtFloat(p.release_ms, 1)},`
    );
    lines.push(
      `        .filter_enabled = ${p.filter_enabled ? "true" : "false"}, ` +
      `.filter_type = ${FILTER_ENUM_NAMES[p.filter_type] || "FILTER_TYPE_LOWPASS"},`
    );
    lines.push(
      `        .filter_cutoff_hz = ${fmtFloat(p.filter_cutoff_hz, 1)}, ` +
      `.filter_resonance = 0.0f, ` +
      `.filter_contour = ${fmtFloat(p.filter_contour, 2)},`
    );
    lines.push(`        .mod_type = ${MOD_ENUM_NAMES[p.mod_type] || "MOD_TYPE_NONE"},`);
    lines.push(
      `        .vib_rate_hz = ${fmtFloat(p.vib_rate_hz, 2)}, ` +
      `.vib_depth_semitones = ${fmtFloat(p.vib_depth_semitones, 2)},`
    );
    lines.push(
      `        .trem_rate_hz = ${fmtFloat(p.trem_rate_hz, 2)}, ` +
      `.trem_depth = ${fmtFloat(p.trem_depth, 2)},`
    );
    lines.push(`        .master_volume = ${fmtFloat(p.master_volume, 2)},`);
    lines.push("    },");
  });

  lines.push("};");
  lines.push("// END_FACTORY_PRESETS");
  return lines.join("\n");
}

async function copyCBlockToClipboard() {
  const code = generateFactoryPresetsCBlock();
  try {
    await navigator.clipboard.writeText(code);
    showToast("Tableau FACTORY_PRESETS copié dans le presse-papiers");
  } catch (_err) {
    showToast("Impossible d'accéder au presse-papiers");
  }
}

// ---------------------------------------------------------------------------
// GESTION DES BANQUES DE SONS
// ---------------------------------------------------------------------------
function resetDeleteConfirmState() {
  if (deleteConfirmTimer !== null) {
    clearTimeout(deleteConfirmTimer);
    deleteConfirmTimer = null;
  }
  deleteConfirmBankId = null;
  els.btnDeleteBank.textContent = "Supprimer";
  els.btnDeleteBank.classList.remove("btn-danger-confirm");
  els.btnDeleteBank.classList.add("btn-danger-ghost");
}

function renderBankBar() {
  const bank = getSelectedBank();
  const isFactory = Boolean(bank && bank.readonly);
  const isDirty = state.dirtySlots.some(Boolean);
  const isCompiled = bank && bank.id === state.compiledBankId;

  els.bankSelect.innerHTML = "";
  state.banks.forEach((b) => {
    const opt = document.createElement("option");
    opt.value = b.id;
    const star = b.id === state.compiledBankId ? "★ " : "";
    const tag = b.readonly ? " (usine)" : "";
    opt.textContent = `${star}${b.name}${tag}`;
    if (b.id === state.selectedBankId) opt.selected = true;
    els.bankSelect.appendChild(opt);
  });

  els.bankStatusPill.classList.remove("status-ok", "status-warn", "status-info");
  if (!state.serverAvailable) {
    els.bankStatusPill.title = "Serveur arrêté (lance python3 editor/server.py)";
    els.bankStatusPill.classList.add("status-warn");
  } else if (isDirty) {
    els.bankStatusPill.title = isFactory
      ? "Modifiée (cloner en nouvelle banque)"
      : "Modifications non sauvegardées";
    els.bankStatusPill.classList.add("status-warn");
  } else if (isCompiled) {
    els.bankStatusPill.title = "À jour dans presets.c";
    els.bankStatusPill.classList.add("status-ok");
  } else {
    els.bankStatusPill.title = "Non active dans presets.c";
    els.bankStatusPill.classList.add("status-info");
  }

  els.btnRenameBank.disabled = !state.serverAvailable || isFactory;
  els.btnDeleteBank.disabled = !state.serverAvailable || isFactory;
  resetDeleteConfirmState();

  if (isFactory && !isDirty && !isCompiled) {
    els.btnCompileBank.textContent = "Activer";
  } else {
    els.btnCompileBank.textContent = "Sauvegarder";
  }
}

async function handleSelectBankChange() {
  const nextId = els.bankSelect.value;
  if (nextId === state.selectedBankId) return;

  const prevBank = getSelectedBank();
  if (state.dirtySlots.some(Boolean)) {
    const discard = confirm(
      `La banque "${prevBank.name}" a des modifications non sauvegardées.\n` +
      "Changer de banque sans sauvegarder ?"
    );
    if (!discard) {
      els.bankSelect.value = state.selectedBankId;
      return;
    }
  }

  const nextBank = state.banks.find((b) => b.id === nextId);
  if (!nextBank) return;

  state.selectedBankId = nextBank.id;
  state.presets = nextBank.presets.map((p) => ({ ...p }));
  state.dirtySlots.fill(false);

  localSynth.loadPreset(state.presets[state.activeSlot]);
  pushPresetToEsp32(state.activeSlot);
  renderAll();
}

async function handleCreateBank(useCurrentPresets = false) {
  const defaultName = `Bank ${state.banks.length}`;
  const name = prompt("Nom de la nouvelle banque de 8 presets :", defaultName);
  if (!name || !name.trim()) return;

  let initialPresets;
  if (useCurrentPresets) {
    initialPresets = state.presets.map((p) => ({ ...p }));
  } else {
    // Initialise les 8 slots avec le son #1 (index 0) de Factory Default
    const baseSound = getFactoryPresetsCopy()[0];
    initialPresets = Array.from({ length: PRESETS_COUNT }, () => ({ ...baseSound }));
  }

  const res = await apiRequest("/api/banks/create", "POST", {
    name: name.trim(),
    presets: initialPresets,
    compile_to_c: true,
  });

  if (res && res.data && res.data.ok) {
    applyBanksPayload(res.data, res.data.created_id);
    showToast(`Banque "${name.trim()}" créée et activée dans src/presets.c`);
  } else {
    showToast(
      res && res.data
        ? `Erreur : ${res.data.error}`
        : "Serveur arrêté — lance `python3 editor/server.py` puis réessaie"
    );
  }
}

async function handleRenameBank() {
  const bank = getSelectedBank();
  if (!bank || bank.readonly) return;

  const newName = prompt("Nouveau nom de la banque :", bank.name);
  if (!newName || !newName.trim() || newName.trim() === bank.name) return;

  const res = await apiRequest("/api/banks/rename", "POST", {
    id: bank.id,
    name: newName.trim(),
  });

  if (res && res.data && res.data.ok) {
    const keepPresets = state.presets.map((p) => ({ ...p }));
    const keepDirty = [...state.dirtySlots];
    applyBanksPayload(res.data, bank.id);
    state.presets = keepPresets;
    state.dirtySlots = keepDirty;
    renderAll();
    showToast(`Banque renommée en "${newName.trim()}"`);
  } else {
    showToast(`Erreur : ${res && res.data ? res.data.error : "serveur inaccessible"}`);
  }
}

async function handleDeleteBank() {
  const bank = getSelectedBank();
  if (!bank || bank.readonly) return;

  // Confirmation directe en 2 clics sans popup
  if (deleteConfirmBankId !== bank.id) {
    deleteConfirmBankId = bank.id;
    els.btnDeleteBank.textContent = "Confirmer ?";
    els.btnDeleteBank.classList.remove("btn-danger-ghost");
    els.btnDeleteBank.classList.add("btn-danger-confirm");
    clearTimeout(deleteConfirmTimer);
    deleteConfirmTimer = setTimeout(resetDeleteConfirmState, 4000);
    return;
  }

  resetDeleteConfirmState();

  const res = await apiRequest("/api/banks/delete", "POST", { id: bank.id });
  if (res && res.data && res.data.ok) {
    applyBanksPayload(res.data, res.data.compiled_bank || FACTORY_BANK_ID);
    showToast(`Banque "${bank.name}" supprimée`);
  } else {
    showToast(`Erreur : ${res && res.data ? res.data.error : "serveur inaccessible"}`);
  }
}

async function handleSaveAndCompileBank() {
  const bank = getSelectedBank();
  const isDirty = state.dirtySlots.some(Boolean);

  if (!state.serverAvailable) {
    const ping = await apiRequest("/api/banks", "GET");
    if (!ping) {
      await copyCBlockToClipboard();
      showToast("Code C copié (lance `python3 editor/server.py` pour l'écriture directe)");
      return;
    }
  }

  if (bank.readonly && isDirty) {
    await handleCreateBank(true);
    return;
  }

  if (bank.readonly) {
    const res = await apiRequest("/api/banks/select", "POST", { id: bank.id });
    if (res && res.data && res.data.ok) {
      applyBanksPayload(res.data, bank.id);
      showToast(`Banque "${bank.name}" activée dans src/presets.c`);
    } else {
      showToast(`Erreur : ${res && res.data ? res.data.error : "serveur inaccessible"}`);
    }
    return;
  }

  const res = await apiRequest("/api/banks/save", "POST", {
    id: bank.id,
    presets: state.presets,
    compile_to_c: true,
  });

  if (res && res.data && res.data.ok) {
    applyBanksPayload(res.data, bank.id);
    showToast(`Banque "${bank.name}" sauvegardée et activée dans src/presets.c`);
  } else {
    showToast(`Erreur : ${res && res.data ? res.data.error : "serveur inaccessible"}`);
  }
}

// ---------------------------------------------------------------------------
// COPIER / COLLER ET DRAG & DROP DES PRESETS
// ---------------------------------------------------------------------------
function loadCopiedPresetFromStorage() {
  try {
    const raw = localStorage.getItem(COPIED_PRESET_STORAGE_KEY);
    if (!raw) return;
    const parsed = JSON.parse(raw);
    if (parsed && typeof parsed === "object" && typeof parsed.name === "string") {
      state.copiedPreset = { ...FACTORY_DEFAULTS[0], ...parsed };
    }
  } catch (_err) {
    // Stockage local indisponible
  }
}

function renderCopyPasteButtons() {
  if (state.copiedPreset) {
    els.btnPastePreset.disabled = false;
    els.btnPastePreset.textContent = "Coller";
    els.btnPastePreset.title = `Coller "${state.copiedPreset.name}" dans P${state.activeSlot}`;
  } else {
    els.btnPastePreset.disabled = true;
    els.btnPastePreset.textContent = "Coller";
    els.btnPastePreset.title = "Copie d'abord un preset pour pouvoir le coller ici";
  }
}

function handleCopyPreset() {
  const src = state.presets[state.activeSlot];
  state.copiedPreset = { ...src };
  try {
    localStorage.setItem(COPIED_PRESET_STORAGE_KEY, JSON.stringify(state.copiedPreset));
  } catch (_err) {
    // Ignoré
  }
  renderCopyPasteButtons();
  showToast(`Preset "${src.name}" (P${state.activeSlot}) copié`);
}

function handlePastePreset() {
  if (!state.copiedPreset) return;

  const slot = state.activeSlot;
  state.presets[slot] = { ...state.copiedPreset };
  state.dirtySlots[slot] = true;

  localSynth.loadPreset(state.presets[slot]);
  pushPresetToEsp32(slot);
  renderAll();
  showToast(`"${state.copiedPreset.name}" collé en P${slot} (clique Sauver & activer pour enregistrer)`);
}

function reorderPresetSlot(fromIdx, toIdx) {
  if (fromIdx === toIdx || fromIdx < 0 || toIdx < 0) return;
  if (fromIdx >= PRESETS_COUNT || toIdx >= PRESETS_COUNT) return;

  const [movedPreset] = state.presets.splice(fromIdx, 1);
  state.presets.splice(toIdx, 0, movedPreset);

  if (state.activeSlot === fromIdx) {
    state.activeSlot = toIdx;
  } else if (fromIdx < state.activeSlot && state.activeSlot <= toIdx) {
    state.activeSlot -= 1;
  } else if (toIdx <= state.activeSlot && state.activeSlot < fromIdx) {
    state.activeSlot += 1;
  }

  const lo = Math.min(fromIdx, toIdx);
  const hi = Math.max(fromIdx, toIdx);
  for (let i = lo; i <= hi; i++) {
    state.dirtySlots[i] = true;
  }

  localSynth.loadPreset(state.presets[state.activeSlot]);
  pushPresetToEsp32(state.activeSlot);
  renderAll();
  showToast(`"${movedPreset.name}" déplacé en P${toIdx} (clique Sauver & activer pour enregistrer)`);
}

// ---------------------------------------------------------------------------
// RENDU DE L'INTERFACE
// ---------------------------------------------------------------------------
function setSegmentedValue(container, val) {
  const target = String(val);
  container.querySelectorAll("button").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.value === target);
  });
}

function renderPresetBank() {
  els.presetBank.innerHTML = "";
  state.presets.forEach((p, idx) => {
    const btn = document.createElement("button");
    btn.type = "button";
    btn.draggable = true;
    btn.className = "preset-slot" + (idx === state.activeSlot ? " active" : "");
    btn.title = "Cliquer pour sélectionner · Glisser-déposer pour réordonner";

    const top = document.createElement("div");
    top.className = "preset-slot-top";

    const badge = document.createElement("span");
    badge.textContent = `P${idx} · ${p.num_voices > 1 ? "POLY" : "MONO"}`;
    top.appendChild(badge);

    if (state.dirtySlots[idx]) {
      const dot = document.createElement("span");
      dot.className = "dirty-dot";
      dot.title = "Modifié (non sauvegardé)";
      top.appendChild(dot);
    }

    const name = document.createElement("div");
    name.className = "preset-slot-name";
    name.textContent = p.name;

    btn.appendChild(top);
    btn.appendChild(name);

    btn.addEventListener("click", () => {
      state.activeSlot = idx;
      localSynth.loadPreset(state.presets[idx]);
      pushPresetToEsp32(idx);
      renderPresetBank();
      renderActivePreset();
      renderCopyPasteButtons();
    });

    btn.addEventListener("dragstart", (ev) => {
      dragFromSlot = idx;
      btn.classList.add("dragging");
      ev.dataTransfer.effectAllowed = "move";
      ev.dataTransfer.setData("text/plain", String(idx));
    });

    btn.addEventListener("dragover", (ev) => {
      if (dragFromSlot === null || dragFromSlot === idx) return;
      ev.preventDefault();
      ev.dataTransfer.dropEffect = "move";
      btn.classList.add("drag-over");
    });

    btn.addEventListener("dragleave", () => {
      btn.classList.remove("drag-over");
    });

    btn.addEventListener("drop", (ev) => {
      ev.preventDefault();
      btn.classList.remove("drag-over");
      const from = dragFromSlot !== null ? dragFromSlot : parseInt(ev.dataTransfer.getData("text/plain"), 10);
      dragFromSlot = null;
      if (!Number.isNaN(from) && from !== idx) {
        reorderPresetSlot(from, idx);
      }
    });

    btn.addEventListener("dragend", () => {
      dragFromSlot = null;
      btn.classList.remove("dragging");
      els.presetBank.querySelectorAll(".drag-over").forEach((el) => el.classList.remove("drag-over"));
    });

    els.presetBank.appendChild(btn);
  });
}

function renderAdsrCurve(p) {
  const aW = Math.max(8, (valToLog(p.attack_ms, 1, 2000) / 1000) * 90);
  const dW = Math.max(8, (valToLog(p.decay_ms, 1, 2000) / 1000) * 90);
  const rW = Math.max(8, (valToLog(p.release_ms, 1, 3000) / 1000) * 90);
  const sustainW = Math.max(24, 320 - aW - dW - rW);
  const scale = 312 / (aW + dW + sustainW + rW);

  const x0 = 4;
  const yBot = 72;
  const yTop = 8;
  const ySus = yBot - p.sustain_level * (yBot - yTop);

  const x1 = x0 + aW * scale;
  const x2 = x1 + dW * scale;
  const x3 = x2 + sustainW * scale;
  const x4 = x3 + rW * scale;

  const linePath = `M ${x0} ${yBot} L ${x1.toFixed(1)} ${yTop} L ${x2.toFixed(1)} ${ySus.toFixed(1)} L ${x3.toFixed(1)} ${ySus.toFixed(1)} L ${x4.toFixed(1)} ${yBot}`;
  els.adsrLine.setAttribute("d", linePath);
  els.adsrFill.setAttribute("d", `${linePath} Z`);
}

function renderActivePreset() {
  const p = state.presets[state.activeSlot];
  els.activeSlotBadge.textContent = `P${state.activeSlot}`;
  els.presetName.value = p.name;

  setSegmentedValue(els.voiceModeGroup, p.num_voices > 1 ? 4 : 1);
  els.glideRow.classList.toggle("dimmed", p.num_voices > 1);

  // Osc 1
  setSegmentedValue(els.osc1WaveGroup, p.osc1_wave);
  els.osc1Octave.value = p.osc1_octave;
  $("val_osc1_octave").textContent = p.osc1_octave > 0 ? `+${p.osc1_octave}` : `${p.osc1_octave}`;
  els.osc1Level.value = p.osc1_level;
  $("val_osc1_level").textContent = `${Math.round(p.osc1_level * 100)} %`;

  // Osc 2
  setSegmentedValue(els.osc2WaveGroup, p.osc2_wave);
  els.osc2Octave.value = p.osc2_octave;
  $("val_osc2_octave").textContent = p.osc2_octave > 0 ? `+${p.osc2_octave}` : `${p.osc2_octave}`;
  els.osc2Detune.value = p.osc2_detune_cents;
  $("val_osc2_detune_cents").textContent = `${p.osc2_detune_cents > 0 ? "+" : ""}${p.osc2_detune_cents.toFixed(1)} cts`;
  els.osc2Level.value = p.osc2_level;
  $("val_osc2_level").textContent = `${Math.round(p.osc2_level * 100)} %`;

  // Mixeur & sortie
  els.noiseLevel.value = p.noise_level;
  $("val_noise_level").textContent = `${Math.round(p.noise_level * 100)} %`;
  els.ringModLevel.value = p.ring_mod_level;
  $("val_ring_mod_level").textContent = `${Math.round(p.ring_mod_level * 100)} %`;
  els.glideMs.value = p.glide_ms;
  $("val_glide_ms").textContent = `${Math.round(p.glide_ms)} ms`;
  els.masterVolume.value = p.master_volume;
  $("val_master_volume").textContent = `${Math.round(p.master_volume * 100)} %`;

  // Enveloppe
  els.attackMs.value = valToLog(p.attack_ms, 1, 2000);
  $("val_attack_ms").textContent = `${Math.round(p.attack_ms)} ms`;
  els.decayMs.value = valToLog(p.decay_ms, 1, 2000);
  $("val_decay_ms").textContent = `${Math.round(p.decay_ms)} ms`;
  els.releaseMs.value = valToLog(p.release_ms, 1, 3000);
  $("val_release_ms").textContent = `${Math.round(p.release_ms)} ms`;
  renderAdsrCurve(p);

  // Filtre RC 1er ordre (LP / BP / HP ; Acid replié sur LP)
  els.filterEnabled.checked = Boolean(p.filter_enabled);
  els.filterControls.classList.toggle("dimmed", !p.filter_enabled);
  const rcFilterType = p.filter_type === 1 || p.filter_type === 2 ? p.filter_type : 0;
  setSegmentedValue(els.filterTypeGroup, rcFilterType);
  els.filterCutoff.value = valToLog(p.filter_cutoff_hz, 20, 12000);
  $("val_filter_cutoff_hz").textContent =
    p.filter_cutoff_hz >= 1000
      ? `${(p.filter_cutoff_hz / 1000).toFixed(2)} kHz`
      : `${Math.round(p.filter_cutoff_hz)} Hz`;
  els.filterContour.value = p.filter_contour;
  $("val_filter_contour").textContent = `${Math.round(p.filter_contour * 100)} %`;

  // Modulation LFO
  setSegmentedValue(els.modTypeGroup, p.mod_type);
  els.vibGroup.classList.toggle("dimmed", p.mod_type !== 1 && p.mod_type !== 2);
  els.tremGroup.classList.toggle("dimmed", p.mod_type !== 3);

  els.vibRate.value = p.vib_rate_hz;
  $("val_vib_rate_hz").textContent = `${Number(p.vib_rate_hz).toFixed(1)} Hz`;
  els.vibDepth.value = p.vib_depth_semitones;
  $("val_vib_depth_semitones").textContent = `${Number(p.vib_depth_semitones).toFixed(2)} st`;
  els.tremRate.value = p.trem_rate_hz;
  $("val_trem_rate_hz").textContent = `${Number(p.trem_rate_hz).toFixed(1)} Hz`;
  els.tremDepth.value = p.trem_depth;
  $("val_trem_depth").textContent = `${Math.round(p.trem_depth * 100)} %`;
}

function renderOctave() {
  setSegmentedValue(els.octaveGroup, state.octave);
}

function renderAll() {
  renderBankBar();
  renderPresetBank();
  renderActivePreset();
  renderOctave();
  renderCopyPasteButtons();
}

// ---------------------------------------------------------------------------
// CLAVIER VIRTUEL 17 TOUCHES (souris + clavier PC)
// ---------------------------------------------------------------------------
const KEY_DEFS = [
  { key: 0,  note: "C",  black: false, code: "KeyA" },
  { key: 1,  note: "C#", black: true,  code: "KeyW" },
  { key: 2,  note: "D",  black: false, code: "KeyS" },
  { key: 3,  note: "D#", black: true,  code: "KeyE" },
  { key: 4,  note: "E",  black: false, code: "KeyD" },
  { key: 5,  note: "F",  black: false, code: "KeyF" },
  { key: 6,  note: "F#", black: true,  code: "KeyT" },
  { key: 7,  note: "G",  black: false, code: "KeyG" },
  { key: 8,  note: "G#", black: true,  code: "KeyY" },
  { key: 9,  note: "A",  black: false, code: "KeyH" },
  { key: 10, note: "A#", black: true,  code: "KeyU" },
  { key: 11, note: "B",  black: false, code: "KeyJ" },
  { key: 12, note: "C",  black: false, code: "KeyK" },
  { key: 13, note: "C#", black: true,  code: "KeyO" },
  { key: 14, note: "D",  black: false, code: "KeyL" },
  { key: 15, note: "D#", black: true,  code: "KeyP" },
  { key: 16, note: "E",  black: false, code: "Semicolon" },
];

const pressedKeys = new Set();
const keyButtons = new Map();
let mouseDragging = false;
let lastMouseKey = null;

function triggerNoteOn(keyIdx) {
  if (pressedKeys.has(keyIdx)) return;
  pressedKeys.add(keyIdx);
  const el = keyButtons.get(keyIdx);
  if (el) el.classList.add("pressed");
  localSynth.noteOn(keyIdx);
  sendSerialCmd(`NOTE_ON ${keyIdx}`);
}

function triggerNoteOff(keyIdx) {
  if (!pressedKeys.has(keyIdx)) return;
  pressedKeys.delete(keyIdx);
  const el = keyButtons.get(keyIdx);
  if (el) el.classList.remove("pressed");
  localSynth.noteOff(keyIdx);
  sendSerialCmd(`NOTE_OFF ${keyIdx}`);
}

function releaseAllNotes() {
  pressedKeys.forEach((k) => {
    const el = keyButtons.get(k);
    if (el) el.classList.remove("pressed");
  });
  pressedKeys.clear();
  localSynth.allNotesOff();
  sendSerialCmd("PANIC");
}

function buildPiano() {
  const whiteCount = KEY_DEFS.filter((k) => !k.black).length;
  let whiteIndex = 0;

  KEY_DEFS.forEach((def) => {
    const btn = document.createElement("div");
    btn.className = def.black ? "key-black" : "key-white";
    btn.dataset.key = String(def.key);
    btn.textContent = def.note;

    if (def.black) {
      btn.style.left = `${(whiteIndex / whiteCount) * 100}%`;
    } else {
      whiteIndex++;
    }

    btn.addEventListener("pointerdown", (ev) => {
      ev.preventDefault();
      mouseDragging = true;
      lastMouseKey = def.key;
      triggerNoteOn(def.key);
    });

    btn.addEventListener("pointerenter", () => {
      if (mouseDragging && lastMouseKey !== def.key) {
        if (lastMouseKey !== null) triggerNoteOff(lastMouseKey);
        lastMouseKey = def.key;
        triggerNoteOn(def.key);
      }
    });

    keyButtons.set(def.key, btn);
    els.pianoKeys.appendChild(btn);
  });

  window.addEventListener("pointerup", () => {
    if (mouseDragging) {
      mouseDragging = false;
      if (lastMouseKey !== null) {
        triggerNoteOff(lastMouseKey);
        lastMouseKey = null;
      }
    }
  });

  const codeToKey = new Map(KEY_DEFS.map((k) => [k.code, k.key]));
  window.addEventListener("keydown", (ev) => {
    if (ev.repeat || document.activeElement === els.presetName) return;
    if (ev.metaKey || ev.ctrlKey || ev.altKey) return;

    if (ev.code === "Minus" || ev.code === "Equal") {
      ev.preventDefault();
      const nextOct = Math.max(1, Math.min(6, state.octave + (ev.code === "Equal" ? 1 : -1)));
      if (nextOct !== state.octave) {
        state.octave = nextOct;
        localSynth.setOctave(nextOct);
        sendSerialCmd(`OCTAVE ${nextOct}`);
        renderOctave();
      }
      return;
    }

    const keyIdx = codeToKey.get(ev.code);
    if (keyIdx !== undefined) {
      ev.preventDefault();
      triggerNoteOn(keyIdx);
    }
  });

  window.addEventListener("keyup", (ev) => {
    const keyIdx = codeToKey.get(ev.code);
    if (keyIdx !== undefined) {
      triggerNoteOff(keyIdx);
    }
  });

  window.addEventListener("blur", () => {
    if (pressedKeys.size > 0) releaseAllNotes();
  });
}

// ---------------------------------------------------------------------------
// LIAISON DES CONTRÔLES
// ---------------------------------------------------------------------------
function bindSegmented(container, field, onAfter) {
  container.addEventListener("click", (ev) => {
    const btn = ev.target.closest("button");
    if (!btn) return;
    const val = Number(btn.dataset.value);
    setSegmentedValue(container, val);
    updateField(field, val);
    if (onAfter) onAfter(val);
  });
}

function bindLinearSlider(input, field, formatter, parser = parseFloat) {
  input.addEventListener("input", () => {
    const val = parser(input.value);
    $(`val_${field}`).textContent = formatter(val);
    updateField(field, val);
    if (field === "sustain_level") renderAdsrCurve(state.presets[state.activeSlot]);
  });
}

function bindLogSlider(input, field, minVal, maxVal, formatter, isAdsr = false) {
  input.addEventListener("input", () => {
    const raw = logToVal(Number(input.value), minVal, maxVal);
    const val = Math.round(raw * 10) / 10;
    $(`val_${field}`).textContent = formatter(val);
    updateField(field, val);
    if (isAdsr) renderAdsrCurve(state.presets[state.activeSlot]);
  });
}

function bindEvents() {
  // Connexion USB au synthé
  els.btnConnect.addEventListener("click", () => {
    if (state.usbConnected) {
      disconnectSerial();
    } else {
      connectSerial();
    }
  });

  // Banques
  els.bankSelect.addEventListener("change", handleSelectBankChange);
  els.btnNewBank.addEventListener("click", () => handleCreateBank(false));
  els.btnRenameBank.addEventListener("click", handleRenameBank);
  els.btnDeleteBank.addEventListener("click", handleDeleteBank);
  els.btnCompileBank.addEventListener("click", handleSaveAndCompileBank);

  // Copier / Coller / Reset presets
  els.btnCopyPreset.addEventListener("click", handleCopyPreset);
  els.btnPastePreset.addEventListener("click", handlePastePreset);

  els.btnResetSlot.addEventListener("click", () => {
    const idx = state.activeSlot;
    if (!confirm(`Réinitialiser le preset P${idx} aux valeurs Factory Default ?`)) return;
    const factoryPresets = getFactoryPresetsCopy();
    const bank = getSelectedBank();
    state.presets[idx] = { ...factoryPresets[idx] };
    state.dirtySlots[idx] = Boolean(bank && !bank.readonly);
    localSynth.loadPreset(state.presets[idx]);
    pushPresetToEsp32(idx);
    renderAll();
    showToast(`Preset P${idx} réinitialisé`);
  });

  els.btnResetAll.addEventListener("click", () => {
    if (!confirm("Réinitialiser les 8 presets aux valeurs Factory Default ?")) return;
    const bank = getSelectedBank();
    state.presets = getFactoryPresetsCopy();
    state.dirtySlots.fill(Boolean(bank && !bank.readonly));
    localSynth.loadPreset(state.presets[state.activeSlot]);
    pushPresetToEsp32(state.activeSlot);
    renderAll();
    showToast("Les 8 presets ont été réinitialisés");
  });

  // Audio PC
  els.btnPcAudio.addEventListener("click", () => {
    setPcAudioEnabled(!state.pcAudioEnabled);
    if (state.pcAudioEnabled) localSynth.ensureStarted();
  });

  // Nom & mode
  els.presetName.addEventListener("input", () => {
    updateField("name", els.presetName.value.slice(0, 23) || "Preset");
  });
  bindSegmented(els.voiceModeGroup, "num_voices", (val) => {
    els.glideRow.classList.toggle("dimmed", val > 1);
  });

  // Oscillateurs
  bindSegmented(els.osc1WaveGroup, "osc1_wave");
  bindLinearSlider(els.osc1Octave, "osc1_octave", (v) => (v > 0 ? `+${v}` : `${v}`), (s) => parseInt(s, 10));
  bindLinearSlider(els.osc1Level, "osc1_level", (v) => `${Math.round(v * 100)} %`);

  bindSegmented(els.osc2WaveGroup, "osc2_wave");
  bindLinearSlider(els.osc2Octave, "osc2_octave", (v) => (v > 0 ? `+${v}` : `${v}`), (s) => parseInt(s, 10));
  bindLinearSlider(els.osc2Detune, "osc2_detune_cents", (v) => `${v > 0 ? "+" : ""}${v.toFixed(1)} cts`);
  bindLinearSlider(els.osc2Level, "osc2_level", (v) => `${Math.round(v * 100)} %`);

  // Mixeur & sortie
  bindLinearSlider(els.noiseLevel, "noise_level", (v) => `${Math.round(v * 100)} %`);
  bindLinearSlider(els.ringModLevel, "ring_mod_level", (v) => `${Math.round(v * 100)} %`);
  bindLinearSlider(els.glideMs, "glide_ms", (v) => `${Math.round(v)} ms`);
  bindLinearSlider(els.masterVolume, "master_volume", (v) => `${Math.round(v * 100)} %`);

  // Enveloppe (Attack / Decay / Release)
  bindLogSlider(els.attackMs, "attack_ms", 1, 2000, (v) => `${Math.round(v)} ms`, true);
  bindLogSlider(els.decayMs, "decay_ms", 1, 2000, (v) => `${Math.round(v)} ms`, true);
  bindLogSlider(els.releaseMs, "release_ms", 1, 3000, (v) => `${Math.round(v)} ms`, true);

  // Filtre RC 1er ordre
  els.filterEnabled.addEventListener("change", () => {
    const enabled = els.filterEnabled.checked;
    els.filterControls.classList.toggle("dimmed", !enabled);
    updateField("filter_enabled", enabled);
  });
  bindSegmented(els.filterTypeGroup, "filter_type");
  bindLogSlider(
    els.filterCutoff, "filter_cutoff_hz", 20, 12000,
    (v) => (v >= 1000 ? `${(v / 1000).toFixed(2)} kHz` : `${Math.round(v)} Hz`)
  );
  bindLinearSlider(els.filterContour, "filter_contour", (v) => `${Math.round(v * 100)} %`);

  // Modulation LFO
  bindSegmented(els.modTypeGroup, "mod_type", (val) => {
    els.vibGroup.classList.toggle("dimmed", val !== 1 && val !== 2);
    els.tremGroup.classList.toggle("dimmed", val !== 3);
  });
  bindLinearSlider(els.vibRate, "vib_rate_hz", (v) => `${v.toFixed(1)} Hz`);
  bindLinearSlider(els.vibDepth, "vib_depth_semitones", (v) => `${v.toFixed(2)} st`);
  bindLinearSlider(els.tremRate, "trem_rate_hz", (v) => `${v.toFixed(1)} Hz`);
  bindLinearSlider(els.tremDepth, "trem_depth", (v) => `${Math.round(v * 100)} %`);

  // Octave
  els.octaveGroup.addEventListener("click", (ev) => {
    const btn = ev.target.closest("button");
    if (!btn) return;
    const oct = parseInt(btn.dataset.value, 10);
    state.octave = oct;
    localSynth.setOctave(oct);
    sendSerialCmd(`OCTAVE ${oct}`);
    renderOctave();
  });
}

// ---------------------------------------------------------------------------
// INITIALISATION
// ---------------------------------------------------------------------------
async function init() {
  loadCopiedPresetFromStorage();
  buildPiano();
  bindEvents();
  localSynth.setOctave(state.octave);
  localSynth.loadPreset(state.presets[state.activeSlot]);
  setPcAudioEnabled(true);
  renderAll();

  const banksRes = await apiRequest("/api/banks", "GET");
  if (banksRes && banksRes.data && banksRes.data.ok) {
    applyBanksPayload(banksRes.data, banksRes.data.compiled_bank || banksRes.data.active_bank);
  } else {
    renderBankBar();
  }
}

init();
