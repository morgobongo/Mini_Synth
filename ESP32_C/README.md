# Synth ESP32 (C / ESP-IDF)

Synthétiseur numérique temps réel écrit en C pur pour **ESP32** (framework **ESP-IDF** via **PlatformIO**). Il gère un clavier matriciel 17 touches sans diodes, deux boutons de contrôle, 8 presets (monophoniques et polyphoniques 4 voix), des effets de modulation, un filtre multimode, une sortie audio 8 bits par DMA sur le DAC interne et un mode **clavier maître BLE-MIDI** (compatible macOS, Windows, iOS, Android et Linux).

---

## Architecture générale (bicœur FreeRTOS)

Le firmware sépare strictement la lecture des entrées matérielles de la synthèse audio afin de garantir un rendu sans coupure (latence par bloc de **4 ms** à **32 kHz**).

```text
+----------------------------------+         Queue FreeRTOS         +-----------------------------------+
| CŒUR 0 — control_task (prio 3)   |     (64 événements synth_t)    | CŒUR 1 — audio_task (prio 5)      |
|                                  | -----------------------------> |                                   |
| - key_matrix_scan() (tous 5 ms)  |  NOTE_ON / NOTE_OFF            | - Vidage non bloquant de la file  |
|   Matrice 4x5, anti-ghosting,    |  SET_PRESET / UPDATE_PRESET    | - synth_engine_render_u8()        |
|   anti-rebond 10 ms              |  SET_OCTAVE / ALL_NOTES_OFF    |   (blocs de 128 échantillons)     |
| - buttons_update()               |                                | - audio_out_write_u8()            |
|   Mode, Octave, combo 2 s        |                                |   DMA continu -> DAC1 (GPIO 25)   |
| - serial_ctrl_poll()             |                                |                                   |
|   Protocole USB 115200 + NVS     |                                |                                   |
| - ble_midi (NimBLE sur Cœur 0)   |                                |                                   |
|   Clavier BLE-MIDI (Logic Pro)   |                                |                                   |
+----------------------------------+                                +-----------------------------------+
```

- **Cœur 0 (`control_task`)** : balaie la matrice clavier, les boutons et les commandes série USB toutes les 5 ms (grâce au tick FreeRTOS réglé à 1000 Hz dans `sdkconfig.defaults`), gère la sauvegarde NVS des presets, puis pousse des événements légers (`synth_event_t`) dans une file sans verrouiller le moteur audio.
- **Cœur 1 (`audio_task`)** : consomme les événements en attente au début de chaque bloc (y compris les mises à jour à chaud `UPDATE_PRESET` sans couper les notes tenues), génère 128 échantillons PCM 8 bits non signés et les envoie au pilote DMA du DAC. L'écriture DMA est bloquante et cadence naturellement la boucle audio.

---

## Structure du projet

```text
ESP32_C/
├── CMakeLists.txt           # Définition du projet ESP-IDF (synth_esp32_c)
├── platformio.ini           # Cible PlatformIO (esp32dev, framework espidf)
├── sdkconfig.defaults       # Tick 1000 Hz, flash 4 Mo / partition 1,5 Mo et BLE NimBLE (Cœur 0)
├── include/
│   ├── hardware_pins.h      # Affectation centralisée des GPIO
│   ├── key_matrix.h         # API de la matrice clavier 4x5 (17 touches)
│   ├── buttons.h            # API des boutons Mode / Octave + combo 2 s
│   ├── presets.h            # Structure preset_t, RAM thread-safe et stockage NVS
│   ├── serial_ctrl.h        # Protocole série USB JSON pour l'éditeur temps réel
│   ├── ble_midi.h           # API Bluetooth Low Energy MIDI (NimBLE, Apple BLE-MIDI 1.0)
│   ├── synth_engine.h       # Moteur de synthèse mono/poly, oscillateurs, ADSR
│   ├── effects.h            # LFO (vibrato, chorus, trémolo) et filtre SVF
│   └── audio_out.h          # Sortie DAC DMA continu (32 kHz, 8 bits)
├── src/
│   ├── CMakeLists.txt       # Enregistrement des sources du composant principal
│   ├── main.c               # Initialisation NVS + BLE, tâches bicœur et file d'événements
│   ├── key_matrix.c         # Balayage drain ouvert, anti-ghosting et anti-rebond
│   ├── buttons.c            # Anti-rebond 30 ms et détection de maintien combiné
│   ├── presets.c            # 8 presets d'usine (FACTORY_PRESETS) + persistance NVS
│   ├── serial_ctrl.c        # Réception UART0 non bloquante et réponses @SYNTH:{...}
│   ├── ble_midi.c           # Serveur GATT BLE-MIDI NimBLE (UUID Apple/MMA, faible latence)
│   ├── synth_engine.c       # Rendu temps réel (PolyBLEP, LUT sinus, LFSR, limiteur)
│   ├── effects.c            # Calcul par bloc des LFO et filtrage SVF échantillon par échantillon
│   └── audio_out.c          # Pilote DAC continu (ESP-IDF v5+) avec repli I2S DAC (v4.x)
├── banks/
│   └── banks.json           # Banques de 8 presets côté PC (Factory Default + banques perso)
└── editor/
    ├── server.py            # Serveur local Python (gère banks.json et écrit la banque active dans src/presets.c)
    ├── index.html           # Interface web locale (sélecteur de banque + Web Serial + Web Audio)
    ├── styles.css           # Thème studio sombre et clavier virtuel
    ├── web_synth.js         # Portage 1:1 du moteur DSP (PolyBLEP, SVF, LFO, DAC 8-bit) en Web Audio
    └── app.js               # Gestion des banques, communication USB temps réel et ADSR SVG
```

---

## Chaîne de traitement audio

Pour chaque bloc de 128 échantillons :

1. **Modulation et filtre (une fois par bloc)** — `effects_update_block()` fait avancer les LFO (vibrato, chorus ou trémolo) et recalcule les coefficients du filtre à variables d'état (SVF) selon le pic d'enveloppe du bloc précédent (`filter_contour`).
2. **Allocation des voix** :
   - **Mode monophonique (`num_voices = 1`)** : pile de priorité à la dernière note (`mono_stack`) avec portamento exponentiel (`glide_ms`) et gestion du legato.
   - **Mode polyphonique (`num_voices = 4`)** : allocation sur 4 voix avec réutilisation de touche active, sélection de voix libre, puis vol de voix (voix en relâchement la plus faible, sinon voix active la plus ancienne).
3. **Génération par voix** :
   - **Oscillateur 1 & 2** : formes d'onde carrée et dent de scie anti-repliement (**PolyBLEP**), triangle, et sinus via table de correspondance (**LUT 256 points** avec interpolation linéaire). L'oscillateur 2 supporte un décalage d'octave et un désaccordage en cents.
   - **Sources additionnelles** : modulation en anneau (`osc1 * osc2`) et bruit blanc généré par registre à décalage (**LFSR 16 bits**).
   - **Enveloppe ADSR** : attaque, déclin, maintien et relâchement indépendants par voix.
4. **Mixage et post-traitement** :
   - Sommation des voix avec marge de dynamique (`0.85` en mono, `0.45` en poly).
   - Application du trémolo et du filtre SVF multimode (`LOWPASS`, `BANDPASS`, `HIGHPASS`, `ACID` avec saturation douce dans la boucle de résonance).
   - Volume général (`master_volume`), limiteur doux au-delà de `±0.85` et quantification en **PCM 8 bits non signé `[0..255]`** centré à `128`.
5. **Sortie matérielle** — `audio_out_write_u8()` transfère le bloc vers le DAC1 interne (GPIO 25) via DMA continu (`dac_continuous` sur ESP-IDF v5+, ou I2S DAC intégré sur ESP-IDF v4.x).

---

## Brochage matériel (`include/hardware_pins.h`)

| Fonction | Broche ESP32 | Configuration |
| :--- | :--- | :--- |
| Sortie audio (DAC1) | `GPIO 25` | DAC interne 8 bits DMA (vers étage de sortie / PAM8302 + jack) |
| LED d'état | `GPIO 2` | Sortie numérique (clignote au démarrage, indique le mode Alt) |
| Bouton **Mode** | `GPIO 33` | Entrée pull-up interne (actif à BAS) |
| Bouton **Octave** | `GPIO 15` | Entrée pull-up interne (actif à BAS) |
| Matrice — Lignes 0..3 | `GPIO 4, 16, 17, 18` | Entrées avec pull-up interne |
| Matrice — Colonnes 0..4 | `GPIO 13, 12, 14, 27, 32` | Sorties drain ouvert (Hi-Z au repos, tirées à BAS une par une) |

### Cartographie de la matrice clavier (4×5, 17 touches)

La matrice étant câblée **sans diodes**, `key_matrix.c` applique un filtre **anti-ghosting** (suppression d'un 4e coin complétant un rectangle avec au moins 2 touches déjà stables) et un **anti-rebond de 10 ms** par touche.

| | Col 0 | Col 1 | Col 2 | Col 3 | Col 4 |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Ligne 0** | 0 | 4 | 8 | 11 | 14 |
| **Ligne 1** | 1 | 5 | 9 | 12 | 15 |
| **Ligne 2** | 2 | 6 | 10 | 13 | 16 |
| **Ligne 3** | 3 | 7 | — | — | — |

L'index `0` correspond à la note la plus grave (C4 à l'octave 2, C5 à l'octave 3 par défaut) et l'index `16` à la plus aiguë.

### Étage de sortie audio (Potentiomètre + Jack Line Out + PAM8302 2,5 W)

La sortie DAC1 (`GPIO 25`) est utilisée en **asymétrique** (un seul DAC suffit ; le différentiel 2 DAC doublerait inutilement l'amplitude à 6,6 Vpp). Le filtre passe-bas analogique (`R1 + C1`) arrondit les marches 32 kHz du DAC et le condensateur `C_dc` retire les 1,65 V continus avant le potentiomètre :

```text
                                                      ┌──[ R_jack : 1 kΩ ]────────► Jack Tip (Line Out)
                                                      │                             Jack Sleeve ── GND
GPIO 25 ──[ R1 : 2,2 kΩ ]──┬──[ C_dc : 10 µF ]──┐     │
                           │    (+ côté ESP)    │     │
                      [ C1 : 4,7 nF ]         [ Pot 10 kΩ log (A10K) ]
                           │                    │  curseur ──┴──[ R_amp : 10 kΩ ]──► A+ (PAM8302)
                          GND                  GND                                   A- ── GND
```

- **Filtre RC (`R1 + C1`)** : coupure vers ~13–18 kHz (`2,2 kΩ + 4,7 nF` ou `1 kΩ + 10 nF`), indispensable côté analogique si un léger sifflement Classe D apparaît.
- **Coupure auto du haut-parleur** : avec un jack 3,5 mm à coupure, fais passer la branche `R_amp` par le contact de coupure du jack vers `A+` (avec une résistance de `100 kΩ` entre `A+` et `GND`).
- **Alimentation PAM8302** : alimenter sur le **5 V (`VIN`)** (pas le 3,3 V de l'ESP32) avec un découplage **100 µF à 470 µF + 100 nF** au plus près du module. Ne jamais relier le `-` du haut-parleur à `GND` (sortie pontée BTL).
- **Sortie ligne** : ce montage passif est conçu pour une entrée ligne (carte son, table de mixage, pédale, enceinte amplifiée), pas pour un casque 32 Ω direct.

---

## Contrôles et presets

### Boutons

- **Mode + Octave maintenus 2 secondes** : bascule entre le **mode Synthé** (LED éteinte) et le **mode BLE-MIDI** (synthé interne muet, notes envoyées en Bluetooth MIDI vers macOS / Logic Pro).
- **En mode Synthé** :
  - **Mode** (appui court au relâchement) : passe au preset suivant et réinitialise l'octave par défaut (`3`).
  - **Octave** (appui court au relâchement) : fait tourner l'octave selon le cycle `3 -> 2 -> 4 -> 3`.
- **En mode BLE-MIDI** :
  - **LED d'état** : **clignotante** en attente de connexion Bluetooth, **fixe** une fois connecté à macOS / Logic Pro.
  - **Mode** : envoie **All Notes Off (MIDI Panic)** pour couper toutes les notes.
  - **Octave** : relâche proprement les notes tenues puis fait tourner l'octave MIDI (`1 -> 2 -> 3 -> 4 -> 1`, où l'octave `2` commence au C central MIDI 60).

### Connexion BLE-MIDI (macOS, Windows, iOS, Android, Linux)

L'ESP32 annonce le périphérique **`ESP32 Synth`** avec le standard universel **BLE-MIDI 1.0 (MMA)** (service `03B80E5A-EDE8-4B33-A751-6CE34EC4C700`), sans chiffrement forcé mais avec appairage *Just Works* supporté pour fonctionner sur tous les systèmes :

- **macOS (Logic Pro, Ableton, GarageBand…)** : ouvre **Configuration audio et MIDI** → **Fenêtre → Afficher le studio MIDI** (`Cmd+2`) → icône **Bluetooth** → **Connecter** à côté de **`ESP32 Synth`**.
- **Windows 10 / 11** : appaire **`ESP32 Synth`** dans **Paramètres Windows → Bluetooth et appareils → Ajouter un appareil**. Il est ensuite utilisable dans les DAW compatibles WinRT MIDI / Windows MIDI Services, ou dans n'importe quel DAW classique (Ableton, FL Studio, Reaper…) via **MIDIberry + loopMIDI**.
- **iOS / iPadOS (GarageBand, synthés AUv3…)** : dans l'app musicale → paramètres **Bluetooth MIDI** → sélectionner **`ESP32 Synth`**.
- **Android** : via les apps MIDI compatibles BLE-MIDI (ex. *MIDI BLE Connect*, *FluidSynth*, *BandLab*…).
- **Linux (BlueZ)** : supporté nativement si le plugin MIDI de BlueZ est activé (`bluetoothctl` → `connect`).

Une fois connecté, maintiens **Mode + Octave pendant 2 secondes** sur le synthé pour passer en mode **BLE-MIDI** (la LED passe fixe, le synthé interne devient muet et les touches jouent directement dans ton DAW).

### Presets de la banque Factory Default (`banks/banks.json`)

| # | Nom | Voix | Oscillateurs & extras | Effets / Filtre |
| :-: | :--- | :---: | :--- | :--- |
| 0 | `Synth` | Mono | Carrée | — |
| 1 | `Dual Lead` | Mono | 2× dents de scie désaccordées (+8 cents) | Vibrato |
| 2 | `MG-1 Bell` | Mono | Carrée + dent de scie (+1 oct.) + ring mod + bruit | Vibrato + Passe-bas |
| 3 | `Acid Wah` | Mono | Dent de scie + carrée (-1 oct.) | Passe-bande résonant + contour |
| 4 | `Sub Bass` | Mono | Sinus + triangle (-1 oct.) | Passe-bas |
| 5 | `Warm Pad` | Poly (4) | 2× dents de scie (+1 oct., +5 cents) | Chorus + Passe-bas |
| 6 | `Tremolo Poly` | Poly (4) | Carrée + ring mod + bruit | Trémolo + Passe-bande |
| 7 | `Space Flute` | Mono | Triangle + sinus (+1 oct.) | Vibrato + Passe-haut |

---

## Éditeur temps réel (Web Audio + Web Serial) et sauvegarde des presets

Le dossier `editor/` fournit une interface graphique locale fonctionnant **même sans ESP32 branché** grâce à un portage 1:1 du moteur DSP en Web Audio (`editor/web_synth.js`), et en connexion USB directe dans **Chrome** ou **Edge** via la **Web Serial API** (aucune dépendance à installer).

### Gestion des banques de sons (côté PC uniquement)

- Toutes tes banques de 8 presets vivent uniquement côté PC dans `banks/banks.json`, avec **Factory Default** protégée comme banque de référence.
- **+ Nouvelle banque** crée une nouvelle banque dont les 8 slots (`P0`..`P7`) sont initialisés avec le son #1 (`Synth`) de **Factory Default** (si tu modifies des presets directement depuis **Factory Default**, **Créer banque & activer** clone tes modifications en cours dans une nouvelle banque).
- **Renommer** et **Supprimer banque** (confirmation directe en 2 clics sans popup, retour automatique sur la banque compilée) gèrent tes banques personnalisées.
- **Seule la banque sélectionnée et activée** (repérée par `★` dans le menu et la pastille verte **Compilée dans `src/presets.c`**) est écrite dans `src/presets.c` (`FACTORY_PRESETS`) et compilée sur l'ESP32 — aucune mémoire flash n'est gaspillée par les autres banques.
- Chaque banque génère une signature unique (`PRESETS_BANK_HASH`) dans `src/presets.c` : lorsque tu flashes une nouvelle banque sur l'ESP32, `presets_init()` détecte le changement et remet automatiquement la NVS au propre pour la nouvelle banque.

### Fonctionnalités de l'éditeur

- **Édition complète temps réel** : Oscillateurs 1 & 2 (forme d'onde, octave, detune, niveau), mixeur (bruit blanc, ring mod, portamento, volume), enveloppe ADSR avec courbe SVG en direct, filtre SVF multimode (curseur logarithmique de coupure, résonance, contour), modulation LFO (vibrato, chorus, trémolo) et nom du preset.
- **Réorganisation par glisser-déposer (drag & drop)** : fais glisser n'importe quel onglet (`P0`..`P7`) sur un autre emplacement pour réordonner tes presets dans la banque (le preset actif suit son nouvel emplacement).
- **Copier / Coller un preset** : copie un preset (**Copier preset**), change de slot et/ou de banque (y compris depuis **Factory Default**), puis clique sur **Coller `"Nom"`** (mémorisé même après un rafraîchissement de la page).
- **Synthétiseur Web Audio intégré (`editor/web_synth.js`)** : joue immédiatement sur les haut-parleurs du PC avec option **Audio PC : ON/OFF** et émulation **DAC 8-bit** fidèle au matériel ESP32.
- **Clavier virtuel & clavier PC** : 17 touches jouables à la souris (glissando supporté) ou au clavier PC (rangées `A–;` pour les blanches, `W–P` pour les noires — position physique identique en AZERTY et QWERTY ; `-` / `=` pour changer d'octave ; bouton **Panic** et coupure auto si la fenêtre perd le focus).

### Mode autonome dans le navigateur (haut-parleurs du PC + gestion des banques)

1. Lance le serveur local depuis `ESP32_C/` :
   ```bash
   python3 editor/server.py
   ```
   Il ouvre automatiquement `http://127.0.0.1:8080/` et charge toutes les banques depuis `banks/banks.json` *(l'éditeur détecte aussi automatiquement `server.py` sur le port `8080` même si la page est ouverte depuis un autre port local)*.
2. Choisis une banque dans le sélecteur **BANQUE** ou clique sur **+ Nouvelle banque** pour repartir de 8 slots initialisés au son #1 (`Synth`).
3. Ajuste tes sons au clavier, réordonne-les par glisser-déposer ou copie/colle des presets entre banques.
4. Clique sur **Sauver & activer dans `presets.c`** : ta banque est sauvegardée dans `banks/banks.json` et devient la seule banque écrite dans `src/presets.c` pour la prochaine compilation (`pio run --target upload`).

### Mode connecté à l'ESP32 (USB)

1. Téléverse le firmware sur l'ESP32 (`pio run --target upload`) et ferme tout moniteur série ouvert.
2. Ouvre `http://127.0.0.1:8080/` (via `python3 editor/server.py`) dans **Chrome** ou **Edge**.
3. Clique sur **Connecter USB** et sélectionne le port série de l'ESP32 : l'éditeur coupe automatiquement l'audio PC (réactivable d'un clic) et te propose de pousser tes éditions hors-ligne vers l'ESP32 ou de charger les presets actuellement dans la carte.
4. Ajuste n'importe quel paramètre en temps réel et sauvegarde :
   - **Sauver preset (Flash)** / **Tout sauver (NVS)** : enregistre tes presets dans la mémoire flash interne **NVS** de l'ESP32 (espace `synth_cfg`, clés `p0`..`p7`). Ils sont rechargés automatiquement à chaque démarrage sans reflasher.
   - **Sauver & activer dans `presets.c`** : sauvegarde la banque dans `banks/banks.json` et remplace le bloc `// BEGIN_FACTORY_PRESETS ... // END_FACTORY_PRESETS` dans `src/presets.c` (avec **Copier code C** en solution de secours).

### API HTTP locale (`editor/server.py`, port `8080`)

- `GET /api/banks` : liste les banques de `banks/banks.json` et indique la banque compilée dans `src/presets.c`
- `POST /api/banks/create` : crée une nouvelle banque de 8 presets et l'active dans `src/presets.c`
- `POST /api/banks/save` : sauvegarde une banque personnalisée et met à jour `src/presets.c`
- `POST /api/banks/select` : écrit une banque existante (dont `factory_default`) dans `src/presets.c`
- `POST /api/banks/rename` / `POST /api/banks/delete` : renomme ou supprime une banque personnalisée

### Protocole série USB (`UART0`, 115200 bauds)

Les commandes envoyées par l'éditeur sont terminées par `\n`. Les réponses du synthé sont préfixées par `@SYNTH:` suivi de JSON afin de cohabiter avec les journaux `ESP_LOGI` :

- `PING` / `GET_ALL` / `GET <0..7>` : synchronisation initiale et lecture des presets
- `SELECT <0..7>` / `OCTAVE <1..6>` : sélection de preset et d'octave
- `SET <0..7> {<champs JSON>}` : mise à jour partielle ou complète en RAM (appliquée à chaud si actif)
- `SAVE <0..7>` / `SAVE_ALL` : écriture persistante en flash NVS
- `RESET <0..7>` / `RESET_ALL` : restauration des valeurs `FACTORY_PRESETS` et suppression NVS
- `NOTE_ON <0..16>` / `NOTE_OFF <0..16>` / `PANIC` : déclenchement de notes de test

---

## Compilation et téléversement

Avec **PlatformIO** depuis le dossier `ESP32_C` :

```bash
# Compiler le firmware
pio run

# Téléverser sur l'ESP32
pio run --target upload

# Ouvrir le moniteur série (115200 bauds)
pio device monitor
```

---

## Conventions du projet

- **Code** : tous les identifiants, noms de fichiers, presets et journaux série (`ESP_LOGI`) sont en **anglais**.
- **Commentaires et documentation** : rédigés de manière directe en **français**.
