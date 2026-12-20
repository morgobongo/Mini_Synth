#!/usr/bin/env python3
"""Serveur local pour l'éditeur Synth ESP32 (gestion des banques + écriture src/presets.c)."""

import argparse
import copy
import json
import os
import re
import sys
import webbrowser
import zlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

EDITOR_DIR = Path(__file__).resolve().parent
PROJECT_DIR = EDITOR_DIR.parent
PRESETS_C_PATH = PROJECT_DIR / "src" / "presets.c"
BANKS_JSON_PATH = PROJECT_DIR / "banks" / "banks.json"

START_MARKER = "// BEGIN_FACTORY_PRESETS"
END_MARKER = "// END_FACTORY_PRESETS"
FACTORY_BANK_ID = "factory_default"

WAVE_NAMES = ["WAVE_SQUARE", "WAVE_SAW", "WAVE_SINE", "WAVE_TRIANGLE"]
FILTER_NAMES = [
    "FILTER_TYPE_LOWPASS",
    "FILTER_TYPE_BANDPASS",
    "FILTER_TYPE_HIGHPASS",
    "FILTER_TYPE_ACID",
]
MOD_NAMES = [
    "MOD_TYPE_NONE",
    "MOD_TYPE_VIBRATO",
    "MOD_TYPE_CHORUS",
    "MOD_TYPE_TREMOLO",
]

WAVE_MAP = {name: i for i, name in enumerate(WAVE_NAMES)}
FILTER_MAP = {name: i for i, name in enumerate(FILTER_NAMES)}
MOD_MAP = {name: i for i, name in enumerate(MOD_NAMES)}

FLOAT_FIELDS = [
    "osc1_level",
    "osc2_detune_cents",
    "osc2_level",
    "noise_level",
    "ring_mod_level",
    "glide_ms",
    "attack_ms",
    "decay_ms",
    "sustain_level",
    "release_ms",
    "filter_cutoff_hz",
    "filter_resonance",
    "filter_contour",
    "vib_rate_hz",
    "vib_depth_semitones",
    "trem_rate_hz",
    "trem_depth",
    "master_volume",
]

INT_FIELDS = [
    "num_voices",
    "osc1_octave",
    "osc2_octave",
]


def find_markers(content: str) -> tuple[int, int]:
    """Localise la plage BEGIN_FACTORY_PRESETS .. END_FACTORY_PRESETS (tolère // ou ///)."""
    m_start = re.search(r"//+\s*BEGIN_FACTORY_PRESETS", content)
    m_end = re.search(r"//+\s*END_FACTORY_PRESETS", content)
    if not m_start or not m_end or m_end.start() <= m_start.start():
        raise ValueError("Marqueurs FACTORY_PRESETS introuvables dans src/presets.c")
    return m_start.start(), m_end.end()


def parse_compiled_bank_id(content: str) -> str:
    """Lit l'identifiant de la banque actuellement compilée dans src/presets.c."""
    m = re.search(r'#define\s+PRESETS_BANK_ID\s+"([^"]+)"', content)
    return m.group(1) if m else FACTORY_BANK_ID


def parse_presets_from_c(content: str) -> list[dict]:
    """Extrait les 8 presets du bloc FACTORY_PRESETS dans src/presets.c."""
    start_idx, end_idx = find_markers(content)
    block = content[start_idx:end_idx]

    body_start = block.find("= {")
    if body_start < 0:
        raise ValueError("Déclaration FACTORY_PRESETS invalide")
    array_body = block[body_start + 3 :]

    entries = re.findall(r"\{([^{}]+)\}", array_body)
    presets = []

    for entry in entries:
        p = {}

        m_name = re.search(r'\.name\s*=\s*"((?:[^"\\]|\\.)*)"', entry)
        if m_name:
            p["name"] = m_name.group(1).replace('\\"', '"').replace("\\\\", "\\")

        for field in INT_FIELDS:
            m = re.search(rf"\.{field}\s*=\s*(-?\d+)", entry)
            if m:
                p[field] = int(m.group(1))

        for field in FLOAT_FIELDS:
            m = re.search(rf"\.{field}\s*=\s*(-?\d+(?:\.\d+)?)f?", entry)
            if m:
                p[field] = float(m.group(1))

        m_fe = re.search(r"\.filter_enabled\s*=\s*(true|false)", entry)
        if m_fe:
            p["filter_enabled"] = m_fe.group(1) == "true"

        for field, enum_map in [
            ("osc1_wave", WAVE_MAP),
            ("osc2_wave", WAVE_MAP),
            ("filter_type", FILTER_MAP),
            ("mod_type", MOD_MAP),
        ]:
            m = re.search(rf"\.{field}\s*=\s*([A-Z0-9_]+)", entry)
            if m and m.group(1) in enum_map:
                p[field] = enum_map[m.group(1)]

        if p:
            presets.append(p)

    return presets


def fmt_float(val: float, decimals: int = 2) -> str:
    s = f"{float(val):.{decimals}f}"
    s = re.sub(r"(\.\d*?[1-9])0+$", r"\1", s)
    s = re.sub(r"\.0+$", ".0", s)
    return f"{s}f"


def escape_c_str(val: str, max_len: int = 23) -> str:
    return str(val).replace("\\", "\\\\").replace('"', '\\"')[:max_len]


def compute_bank_hash(bank_id: str, presets: list[dict]) -> int:
    """Calcule une signature 32 bits unique pour la banque compilée."""
    payload = json.dumps({"id": bank_id, "presets": presets}, sort_keys=True).encode("utf-8")
    h = zlib.crc32(payload) & 0xFFFFFFFF
    return h if h != 0 else 1


def generate_factory_c_block(bank: dict) -> str:
    """Génère le bloc C FACTORY_PRESETS pour la seule banque sélectionnée."""
    bank_id = bank["id"]
    bank_name = bank["name"]
    presets = bank["presets"]
    bank_hash = compute_bank_hash(bank_id, presets)

    lines = [
        START_MARKER,
        f'#define PRESETS_BANK_ID "{escape_c_str(bank_id, 48)}"',
        f'#define PRESETS_BANK_NAME "{escape_c_str(bank_name, 48)}"',
        f"#define PRESETS_BANK_HASH 0x{bank_hash:08X}UL",
        "",
        "static const preset_t FACTORY_PRESETS[PRESETS_COUNT] = {",
    ]

    for idx, p in enumerate(presets):
        voices = 4 if int(p.get("num_voices", 1)) > 1 else 1
        mode_label = f"poly {voices} voix" if voices > 1 else "mono"
        name = p.get("name", f"Preset {idx}")
        osc1_w = WAVE_NAMES[int(p.get("osc1_wave", 0)) % len(WAVE_NAMES)]
        osc2_w = WAVE_NAMES[int(p.get("osc2_wave", 0)) % len(WAVE_NAMES)]
        flt_t = FILTER_NAMES[int(p.get("filter_type", 0)) % len(FILTER_NAMES)]
        mod_t = MOD_NAMES[int(p.get("mod_type", 0)) % len(MOD_NAMES)]
        flt_en = "true" if p.get("filter_enabled", False) else "false"

        lines.append(f"    // {idx} : {name} ({mode_label})")
        lines.append("    {")
        lines.append(f'        .name = "{escape_c_str(name)}",')
        lines.append(f"        .num_voices = {voices},")
        lines.append(
            f"        .osc1_wave = {osc1_w}, .osc1_octave = {int(p.get('osc1_octave', 0))}, "
            f".osc1_level = {fmt_float(p.get('osc1_level', 1.0), 2)},"
        )
        lines.append(
            f"        .osc2_wave = {osc2_w}, .osc2_octave = {int(p.get('osc2_octave', 0))}, "
            f".osc2_detune_cents = {fmt_float(p.get('osc2_detune_cents', 0.0), 1)}, "
            f".osc2_level = {fmt_float(p.get('osc2_level', 0.0), 2)},"
        )
        lines.append(
            f"        .noise_level = {fmt_float(p.get('noise_level', 0.0), 2)}, "
            f".ring_mod_level = {fmt_float(p.get('ring_mod_level', 0.0), 2)},"
        )
        lines.append(f"        .glide_ms = {fmt_float(p.get('glide_ms', 0.0), 1)},")
        lines.append(
            f"        .attack_ms = {fmt_float(p.get('attack_ms', 2.0), 1)}, "
            f".decay_ms = {fmt_float(p.get('decay_ms', 2.0), 1)}, "
            f".sustain_level = {fmt_float(p.get('sustain_level', 1.0), 2)}, "
            f".release_ms = {fmt_float(p.get('release_ms', 5.0), 1)},"
        )
        lines.append(f"        .filter_enabled = {flt_en}, .filter_type = {flt_t},")
        lines.append(
            f"        .filter_cutoff_hz = {fmt_float(p.get('filter_cutoff_hz', 10000.0), 1)}, "
            f".filter_resonance = {fmt_float(p.get('filter_resonance', 0.0), 2)}, "
            f".filter_contour = {fmt_float(p.get('filter_contour', 0.0), 2)},"
        )
        lines.append(f"        .mod_type = {mod_t},")
        lines.append(
            f"        .vib_rate_hz = {fmt_float(p.get('vib_rate_hz', 0.0), 2)}, "
            f".vib_depth_semitones = {fmt_float(p.get('vib_depth_semitones', 0.0), 2)},"
        )
        lines.append(
            f"        .trem_rate_hz = {fmt_float(p.get('trem_rate_hz', 0.0), 2)}, "
            f".trem_depth = {fmt_float(p.get('trem_depth', 0.0), 2)},"
        )
        lines.append(f"        .master_volume = {fmt_float(p.get('master_volume', 0.55), 2)},")
        lines.append("    },")

    lines.append("};")
    lines.append(END_MARKER)
    return "\n".join(lines)


def write_c_block_to_presets_file(new_c_block: str) -> None:
    """Remplace uniquement la section FACTORY_PRESETS dans src/presets.c."""
    clean_block = new_c_block.strip()
    if not clean_block.startswith(START_MARKER) or not clean_block.endswith(END_MARKER):
        raise ValueError("Bloc C invalide (marqueurs BEGIN/END manquants)")

    content = PRESETS_C_PATH.read_text(encoding="utf-8")
    start_idx, end_idx = find_markers(content)
    updated = content[:start_idx] + clean_block + content[end_idx:]

    tmp_path = PRESETS_C_PATH.with_suffix(".c.tmp")
    tmp_path.write_text(updated, encoding="utf-8")
    os.replace(tmp_path, PRESETS_C_PATH)


def slugify_bank_id(name: str, existing_ids: set[str]) -> str:
    base = re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_") or "bank"
    base = base[:32]
    candidate = base
    suffix = 2
    while candidate in existing_ids:
        candidate = f"{base}_{suffix}"
        suffix += 1
    return candidate


def load_banks_store() -> dict:
    """Charge banks/banks.json (le crée depuis src/presets.c s'il est absent)."""
    if not BANKS_JSON_PATH.exists():
        BANKS_JSON_PATH.parent.mkdir(parents=True, exist_ok=True)
        content = PRESETS_C_PATH.read_text(encoding="utf-8")
        presets = parse_presets_from_c(content)
        store = {
            "active_bank": FACTORY_BANK_ID,
            "banks": [
                {
                    "id": FACTORY_BANK_ID,
                    "name": "Factory Default",
                    "readonly": True,
                    "presets": presets,
                }
            ],
        }
        save_banks_store(store)
        return store

    store = json.loads(BANKS_JSON_PATH.read_text(encoding="utf-8"))
    if "banks" not in store or not store["banks"]:
        raise ValueError("banks/banks.json ne contient aucune banque")
    return store


def save_banks_store(store: dict) -> None:
    BANKS_JSON_PATH.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = BANKS_JSON_PATH.with_suffix(".json.tmp")
    tmp_path.write_text(json.dumps(store, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    os.replace(tmp_path, BANKS_JSON_PATH)


def find_bank(store: dict, bank_id: str) -> dict | None:
    for bank in store["banks"]:
        if bank["id"] == bank_id:
            return bank
    return None


def compile_bank_to_presets_c(bank: dict) -> None:
    c_block = generate_factory_c_block(bank)
    write_c_block_to_presets_file(c_block)


def build_banks_response(store: dict) -> dict:
    compiled_id = FACTORY_BANK_ID
    if PRESETS_C_PATH.exists():
        compiled_id = parse_compiled_bank_id(PRESETS_C_PATH.read_text(encoding="utf-8"))
    return {
        "ok": True,
        "active_bank": store.get("active_bank", FACTORY_BANK_ID),
        "compiled_bank": compiled_id,
        "banks": store["banks"],
    }


class ReusableThreadingHTTPServer(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True


class EditorRequestHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(EDITOR_DIR), **kwargs)

    def _send_cors_headers(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")

    def _send_json(self, status: int, payload: dict):
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self._send_cors_headers()
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _read_json_body(self) -> dict:
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length).decode("utf-8") if length > 0 else "{}"
        return json.loads(raw)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_OPTIONS(self):
        self.send_response(204)
        self._send_cors_headers()
        self.end_headers()

    def do_GET(self):
        path = self.path.split("?")[0]

        if path == "/api/banks":
            try:
                store = load_banks_store()
                self._send_json(200, build_banks_response(store))
            except Exception as err:
                self._send_json(500, {"ok": False, "error": str(err)})
            return

        if path == "/api/presets":
            try:
                content = PRESETS_C_PATH.read_text(encoding="utf-8")
                presets = parse_presets_from_c(content)
                self._send_json(200, {"ok": True, "presets": presets, "path": "src/presets.c"})
            except Exception as err:
                self._send_json(500, {"ok": False, "error": str(err)})
            return

        super().do_GET()

    def do_POST(self):
        path = self.path.split("?")[0]

        try:
            payload = self._read_json_body()
        except Exception as err:
            self._send_json(400, {"ok": False, "error": f"JSON invalide : {err}"})
            return

        # Création d'une nouvelle banque de 8 presets
        if path == "/api/banks/create":
            try:
                store = load_banks_store()
                name = str(payload.get("name", "")).strip()[:40]
                if not name:
                    raise ValueError("Nom de banque requis")

                existing_ids = {b["id"] for b in store["banks"]}
                new_id = slugify_bank_id(name, existing_ids)

                presets = payload.get("presets")
                if not isinstance(presets, list) or len(presets) != 8:
                    factory_bank = find_bank(store, FACTORY_BANK_ID) or store["banks"][0]
                    base_sound = factory_bank["presets"][0]
                    presets = [copy.deepcopy(base_sound) for _ in range(8)]

                new_bank = {
                    "id": new_id,
                    "name": name,
                    "readonly": False,
                    "presets": presets,
                }
                store["banks"].append(new_bank)
                store["active_bank"] = new_id
                save_banks_store(store)

                if payload.get("compile_to_c", True):
                    compile_bank_to_presets_c(new_bank)

                resp = build_banks_response(store)
                resp["created_id"] = new_id
                self._send_json(200, resp)
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        # Sauvegarde d'une banque existante (+ compilation optionnelle vers src/presets.c)
        if path == "/api/banks/save":
            try:
                store = load_banks_store()
                bank_id = str(payload.get("id", ""))
                bank = find_bank(store, bank_id)
                if not bank:
                    raise ValueError("Banque introuvable")
                if bank.get("readonly"):
                    raise ValueError("La banque Factory Default est protégée")

                presets = payload.get("presets")
                if not isinstance(presets, list) or len(presets) != 8:
                    raise ValueError("Une banque doit contenir exactement 8 presets")

                bank["presets"] = presets
                if "name" in payload and str(payload["name"]).strip():
                    bank["name"] = str(payload["name"]).strip()[:40]

                store["active_bank"] = bank_id
                save_banks_store(store)

                if payload.get("compile_to_c", True):
                    compile_bank_to_presets_c(bank)

                self._send_json(200, build_banks_response(store))
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        # Sélectionne une banque pour être la seule compilée dans src/presets.c
        if path == "/api/banks/select":
            try:
                store = load_banks_store()
                bank_id = str(payload.get("id", ""))
                bank = find_bank(store, bank_id)
                if not bank:
                    raise ValueError("Banque introuvable")

                store["active_bank"] = bank_id
                save_banks_store(store)
                compile_bank_to_presets_c(bank)
                self._send_json(200, build_banks_response(store))
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        # Renomme une banque personnalisée
        if path == "/api/banks/rename":
            try:
                store = load_banks_store()
                bank_id = str(payload.get("id", ""))
                new_name = str(payload.get("name", "")).strip()[:40]
                bank = find_bank(store, bank_id)
                if not bank:
                    raise ValueError("Banque introuvable")
                if bank.get("readonly"):
                    raise ValueError("Impossible de renommer Factory Default")
                if not new_name:
                    raise ValueError("Nom de banque invalide")

                bank["name"] = new_name
                save_banks_store(store)

                compiled_id = parse_compiled_bank_id(PRESETS_C_PATH.read_text(encoding="utf-8"))
                if compiled_id == bank_id:
                    compile_bank_to_presets_c(bank)

                self._send_json(200, build_banks_response(store))
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        # Supprime une banque personnalisée
        if path == "/api/banks/delete":
            try:
                store = load_banks_store()
                bank_id = str(payload.get("id", ""))
                bank = find_bank(store, bank_id)
                if not bank:
                    raise ValueError("Banque introuvable")
                if bank.get("readonly"):
                    raise ValueError("Impossible de supprimer Factory Default")

                store["banks"] = [b for b in store["banks"] if b["id"] != bank_id]
                compiled_id = parse_compiled_bank_id(PRESETS_C_PATH.read_text(encoding="utf-8"))
                if store.get("active_bank") == bank_id:
                    store["active_bank"] = FACTORY_BANK_ID
                save_banks_store(store)

                if compiled_id == bank_id:
                    fallback = find_bank(store, FACTORY_BANK_ID) or store["banks"][0]
                    compile_bank_to_presets_c(fallback)

                self._send_json(200, build_banks_response(store))
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        # Compatibilité : écriture directe d'un bloc C brut
        if path == "/api/presets":
            try:
                c_block = payload.get("c_block", "")
                write_c_block_to_presets_file(c_block)
                self._send_json(200, {"ok": True, "path": "src/presets.c"})
            except Exception as err:
                self._send_json(400, {"ok": False, "error": str(err)})
            return

        self._send_json(404, {"ok": False, "error": "not_found"})

    def log_message(self, fmt, *args):
        if args and "/api/" in str(args[0]):
            sys.stdout.write(f"[editor] {fmt % args}\n")
            sys.stdout.flush()


def main():
    parser = argparse.ArgumentParser(description="Serveur local pour l'éditeur Synth ESP32")
    parser.add_argument("--port", type=int, default=8080, help="Port HTTP local (défaut : 8080)")
    parser.add_argument("--no-browser", action="store_true", help="Ne pas ouvrir le navigateur automatiquement")
    args = parser.parse_args()

    url = f"http://127.0.0.1:{args.port}/"
    server = ReusableThreadingHTTPServer(("127.0.0.1", args.port), EditorRequestHandler)
    print(f"Éditeur Synth ESP32 prêt sur {url}")
    print(f"Banques       : {BANKS_JSON_PATH}")
    print(f"Cible C ESP32 : {PRESETS_C_PATH}")
    print("Appuie sur Ctrl+C pour arrêter.")

    if not args.no_browser:
        webbrowser.open(url)

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nArrêt du serveur.")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
