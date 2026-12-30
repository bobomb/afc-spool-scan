# Spool Station Touch UI — Development Plan

How to build the touch UI. **What** to build (decisions, functions, layout)
lives in [touch-ui-plan.md](touch-ui-plan.md); that file wins on conflict.

Development happens on a Windows PC (VS Code + GitHub Copilot) using simulated
hardware. Code is pushed to the fork and pulled onto `spoolpi` for real-hardware
testing and deployment.

Keep this file current: tick tasks when done, add findings to
[§10 Notes](#10-notes-and-findings), and record decisions in the product
plan's decision log.

---

## 1. Workflow

```mermaid
flowchart LR
  W[Windows PC<br/>code, sim service, LVGL Windows simulator] -->|git push| GH[github.com/bobomb/afc-spool-scan<br/>branch touch-ui]
  GH -->|git pull, build, restart| A[spoolpi<br/>real scale, scanner, printers, DSI panel]
```

| Item | Value |
|---|---|
| Repository | `https://github.com/bobomb/afc-spool-scan` (fork of `kekiefer/afc-spool-scan`) |
| Working branch | `touch-ui` (based on `spool-weight`) |
| spoolpi checkout | `/home/pi/afc-spool-scan`, remotes `origin` (upstream) and `fork` (bobomb) |
| spoolpi address | `192.0.2.10` (user `pi`, SSH key access) |
| Spoolman (from LAN) | `http://192.0.2.10:7912/api/v1` |
| Kilo Moonraker | `http://192.0.2.11:7125` |
| Yankee Moonraker | `http://192.0.2.12:7125` |

spoolpi keeps running the existing `usb-qr-scanner.service` (bash) until the
cutover task [P4](#p--spoolpi-deployment).

## 2. Windows environment

Install (PowerShell):

```powershell
winget install --id Git.Git
winget install --id Python.Python.3.13
winget install --id Kitware.CMake
winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --passive"
```

Reuse existing installations when available. Visual Studio 2022 Community
with the C++ build tools and a Windows SDK satisfies the Build Tools
requirement; a second Visual Studio installation is not needed.

VS Code extensions: C/C++, CMake Tools, Python, GitHub Copilot Chat.

Clone and prepare:

```powershell
git config --global core.autocrlf false
git clone https://github.com/bobomb/afc-spool-scan.git
cd afc-spool-scan
git checkout touch-ui
py -3.13 -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -e ".[dev]"
```

`.gitattributes` forces LF line endings; bash and Python scripts run on spoolpi
and break with CRLF.

## 3. Target repository layout

```
afc-spool-scan/
├─ station/                    Python spool-station service
│  ├─ __main__.py              python -m station
│  ├─ app.py                   wires state, sims/hardware, clients, actions, IPC
│  ├─ config.py                config.env + env vars + CLI flags
│  ├─ state.py                 state model and change notifications
│  ├─ ipc.py                   TCP NDJSON server (§5)
│  ├─ web.py                   read-only web view: page, /api/state, /ws (§5.4)
│  ├─ webui/                   the web view's index.html, style.css, app.js
│  ├─ qr.py                    spool ID extraction (port of bash parser)
│  ├─ rules.py                 weight acceptance, sanity check (pure)
│  ├─ actions.py               lookup, weigh, load, assign, empty, undo
│  ├─ scanflow.py              scan modes immediate / countdown / fill
│  ├─ activity.py              activity log + undo records (JSONL)
│  ├─ settings.py              UI-changeable settings (JSON)
│  ├─ audio.py                 wraps audible-cue.py; no-op on Windows
│  ├─ spoolman.py              Spoolman REST client
│  ├─ catalog.py               cached Spoolman details (initial weight, colours) for lanes
│  ├─ moonraker.py             Moonraker WebSocket client
│  ├─ printers.py              all printers (Load always targets every printer)
│  ├─ scale/{dymo.py,source.py,hidraw.py,sim.py}
│  ├─ scanner/{keymap.py,evdev_reader.py,sim.py}
│  ├─ sim/printers.py          fixture-driven fake Moonraker + AFC
│  ├─ sim/spoolman.py          fixture-driven fake Spoolman
│  ├─ sim/fixtures/            printers/*.json, spoolman/spools.json
│  ├─ simcontrol.py            sim.* IPC actions
│  └─ simctl.py                python -m station.simctl (drive simulation)
├─ tests/                      pytest
├─ ui/                         LVGL C++ application
│  ├─ CMakeLists.txt, CMakePresets.json, lv_conf.h
│  ├─ src/{main.cpp, app.cpp, platform_*.cpp, ipc_client.cpp, model.cpp, view_model.cpp, theme.cpp, screens/, widgets/, fonts/}
│  ├─ tests/                   doctest unit tests
│  ├─ samples/*.json           sample states for snapshot mode
│  └─ scripts/tour.script      scripted screenshot tour
├─ scripts/{capture-fixtures.py, make-ui-samples.py, install-spoolpi.sh, deploy-spoolpi.ps1}
├─ systemd/{spool-station.service, spool-station-ui.service, README.md}
├─ pyproject.toml
└─ existing scripts (usb-qr-scanner-read.sh, spool-scale-update.sh, dymo-scale-read.py, audible-cue.py, …)
```

Existing scripts must keep working unchanged until cutover.
`dymo-scale-read.py` now imports `station/scale/dymo.py` (standard library
only), so the `station/` directory must stay next to it.

## 4. Runtime modes and safety

| Setting (CLI / `config.env`) | Values | Windows default | spoolpi default |
|---|---|---|---|
| `--hardware` / `STATION_HARDWARE` | `sim`, `real` | `sim` | `real` |
| `--printers` / `STATION_PRINTERS` | `sim`, `live` | `sim` | `live` |
| `--spoolman` / `STATION_SPOOLMAN` | `sim`, `live` | `sim` | `live` |
| `--writes` / `STATION_WRITES` | `off`, `on` | `off` | `on` |
| `--ipc-host` / `STATION_IPC_HOST` | address | `127.0.0.1` | `127.0.0.1` |
| `--ipc-port` / `STATION_IPC_PORT` | port | `7913` | `7913` |
| `--web-host` / `STATION_WEB_HOST` | address of the read-only web view (§5.4) | `127.0.0.1` | `0.0.0.0` |
| `--web-port` / `STATION_WEB_PORT` | port, or `off` | `7914` | `7914` |
| `--state-dir` / `STATION_STATE_DIR` | path | `%LOCALAPPDATA%\spool-station` | `~/.local/state/spool-station` |
| `--log-level` / `STATION_LOG_LEVEL` | `DEBUG`…`ERROR` | `INFO` | `INFO` |
| `--sim-fixtures` / `STATION_SIM_FIXTURES` | fixture dir | built-in synthetic | — |
| `SPOOLMAN_URL` | URL | `http://192.0.2.10:7912/api/v1` for live reads | `http://127.0.0.1:7912/api/v1` |
| `PRINTERS` | `Name=host:port,…` (order = card order, left to right); `Name=bambuddy:<printer id>` is a Bambu printer behind Bambuddy | `Kilo=192.0.2.11:7125,Yankee=192.0.2.12:7125` | same |
| `BAMBUDDY_URL` | URL | `http://127.0.0.1:8010` | same |
| `BAMBUDDY_API_KEY` / `BAMBUDDY_API_KEY_FILE` | key, or an env-style file with a `BAMBUDDY_API_KEY=` line (e.g. Bambuddy's `secrets.env`) | — | — |
| `BAMBU_ACCESS_CODE` / `BAMBU_ACCESS_CODE_FILE` | the Bambu printer's LAN access code, or an env-style file with a `BAMBU_ACCESS_CODE=` line; enables the remaining-weight command (§6.7) | — | — (the simulator needs none) |
| `--bambuddy-writes` / `BAMBUDDY_WRITES` | `on`, `off` | follows `--writes` | follows `--writes` |

Precedence: platform defaults < `config.env` < environment < CLI flags.

- `--writes off` logs Spoolman writes and G-code instead of sending them to
  **live** services; actions return `ok: true` with `dry_run: true` and a
  "Dry run: …" message, and dry-run activity entries are not undoable.
  Reads (spool lookup, printer subscriptions) still work against live
  services. Simulated services (`sim`) are in-memory and always accept writes.
  A second guard sits in the clients: with writes off the Moonraker client
  only sends `server.info`, `server.database.get_item` and
  `printer.objects.list/query/subscribe`, the Bambuddy client only `GET`
  (and `POST /auth/ws-token`), and the
  Spoolman client only sends `GET`.
- `BAMBUDDY_WRITES` overrides `--writes` for Bambuddy only, so a Bambu
  printer can run read-only beside writing Moonraker printers (or the
  reverse). With Bambuddy writes off the next spool is still armed (that is
  local) and an insertion is logged as "Dry run: would assign …".
- The Bambuddy API key is never logged or shown (`Config` hides it from
  `repr`); keep it in the git-ignored `config.env` or point
  `BAMBUDDY_API_KEY_FILE` at Bambuddy's own secrets file. The same goes for
  `BAMBU_ACCESS_CODE`; the printer's LAN address and serial (read from
  Bambuddy) are never logged or published either. `BAMBUDDY_WRITES` also
  guards the remaining-weight command.
- Never enable `--writes on` against the real printers from Windows except for
  a deliberate test with a known spare spool.
- Tests never touch the network; they use mocks and fixtures.
- `PRINTERS` supersedes `MOONRAKER_HOSTS`; if absent, fall back to
  `MOONRAKER_HOSTS` with the host as the display name.
- `config.env` is git-ignored and machine-specific; keep
  `config.env.example` updated with every new key.

Simulation control (`python -m station.simctl`):

```text
simctl scale 984.0            # stable reading in grams
simctl scale 12.5 --oz        # stable reading reported in ounces
simctl scale --status motion  # fault|zero|motion|stable|under|over|calibrate|rezero|absent
simctl scan WEB+SPOOLMAN:S-97 # inject a QR scan
simctl printer kilo --disconnect / --connect
simctl printer yankee --lane lane2 --spool 97 --status Ready
simctl printer kilo --insert lane4       # AFC tags it with the pending spool
simctl printer kilo --restart            # Klipper restart (clears pending)
simctl printer yankee --print printing --progress 0.4
simctl printer yankee --error "lane4 jam" / --clear-error
simctl spoolman --offline / --online
simctl request weigh '{"spool_id": 97}'    # any protocol action
simctl state [topic]                       # print the snapshot
```

`simctl` uses the same IPC port; `sim.*` actions exist only for simulated
components.

## 5. IPC protocol v1

TCP on `127.0.0.1:7913`, UTF-8 newline-delimited JSON, one object per line.
TCP (not a Unix socket) so the same code runs on Windows, where Python's
asyncio has no Unix socket support.

### 5.1 Messages

| Direction | `type` | Purpose |
|---|---|---|
| S→UI | `hello` | `{"type":"hello","protocol":1,"service_version":"…"}` on connect |
| S→UI | `snapshot` | Full state after `hello` and after reconnect |
| S→UI | `event` | `{"type":"event","topic":"<topic>","data":{…}}` incremental update |
| UI→S | `request` | `{"type":"request","id":"u-12","action":"<action>","args":{…}}` |
| S→UI | `result` | `{"type":"result","id":"u-12","ok":true,"message":"…","activity_id":"…"}` |

Event topics: `scale`, `scan`, `spool`, `printer`, `activity`, `health`,
`settings`. The `data` of a topic event replaces that topic's subtree in the
snapshot; a `printer` event carries one printer and replaces the entry in
`printers` with the same `key`.

`hello` also carries `hardware`, `printers`, `spoolman` (`sim`/`real`/`live`)
and `writes`. Requests run concurrently; events caused by a request are sent
before its `result`. Malformed lines get a `result` with `id: null` (or the
request's id) and `code: invalid_args`; the connection stays open. Lines over
1 MiB close the connection.

### 5.2 State snapshot

```json
{
  "scale": {"present": true, "status": "stable", "grams": 984.0, "source_unit": "g"},
  "scan": {"last_code": "WEB+SPOOLMAN:S-97", "spool_id": 97, "at": "2026-10-13T21:00:00Z"},
  "spool": {
    "id": 97, "vendor": "Sunlu", "name": "ABS White", "material": "ABS",
    "color": "#FFFFFF", "remaining_g": 454.7, "spool_weight_g": 180.0,
    "expected_gross_g": 634.7, "location": null, "last_used": "2026-10-01T07:16:18Z",
    "archived": false, "low_stock": false
  },
  "printers": [
    {
      "name": "Kilo", "connected": true, "print_state": "complete",
      "progress": 1.0, "afc_state": "Idle", "afc_error": null,
      "current_load": "lane2", "pending_spool": 97,
      "lanes": [
        {"lane": "lane1", "map": "T0", "spool_id": 84, "material": "PLA",
         "color": "#FFFFFF", "remaining_g": 888.0, "filament_status": "Ready",
         "tool_loaded": false, "low_stock": false}
      ]
    }
  ],
  "health": {"spoolman": true, "scale": true, "scanner": true},
  "activity": [
    {"id": "a-41", "at": "…", "action": "weigh_load", "spool_id": 97,
     "printers": ["Kilo"], "ok": true, "message": "984 g saved; next spool set", "undoable": true}
  ],
  "settings": {
    "scan_mode": "immediate", "theme": "dark",
    "sanity_threshold_g": 50, "sanity_threshold_pct": 10,
    "low_stock_g": 100, "undo_depth": 20, "idle_dim_s": 120, "idle_off_s": 300
  }
}
```

Scale `status` values: `absent`, `fault`, `zero`, `motion`, `stable`,
`under`, `over`, `calibrate`, `rezero` (HID status bytes per product plan
§6.3).

Additive fields implemented beyond the example above (all protocol 1):

| Subtree | Fields |
|---|---|
| `service` | `version`, `protocol`, `hardware`, `printers`, `spoolman`, `writes`, `dry_run` (writes off with a live service), `bambuddy_writes` (only with a Bambuddy printer) |
| `scale` | `stable`; derived against the current spool: `tare_g`, `net_g`, `expected_g`, `delta_g`, `check` (`ok`, `warn`, `tare_unknown` or null) — the sanity rule stays in the service |
| `scan` | `action` (what a scan runs: `weigh_load` (default), `weigh` or `load`; picked with `set_scan_action`, back to `weigh_load` on `sleep` and at service start), `countdown` `{spool_id, action, remaining_s}` (published each second) and `prompt` `{kind: "confirm_weigh", spool_id, message, gross_g, tare_g, net_g, expected_g, delta_g}` when a scan skipped saving a suspicious weight |
| `spool` | `found` (false → `{id, found, message}` only), `initial_weight_g`, `used_weight_g`, `tare_source` (`spool`, `filament`, `vendor`), `colors` (every filament colour, from `multi_color_hexes`; `color` is the first) |
| `printers[]` | `key`, `display_name` (the printer name set in Mainsail or Bambuddy, else null; the UI shows it instead of `name`), `kind` (`moonraker` or `bambuddy`), `off` (a Bambu printer switched off while Bambuddy runs: not an error, Load skips it), `klippy_state` (Bambuddy: `ready`, `off` or `disconnected`), `filename`, `pending_confirmed`; `afc_state`/`afc_error` carry the filament system state/error (Bambu: the HMS warning or error); lanes add `status`, `prep`, `load`, `remaining_pct` (lane `weight` as % of the spool's initial weight in Spoolman; null until known), `colors` (Spoolman colours, else the AFC lane or AMS tray colour) and `settings_pending` (Bambu slot settings apply after the print). Bambu lanes are the AMS 3H slots `3H-1`…`3H-9`; `map` is the tool their hotend is (`T1`…`T9`, numbered from 1 as on the H3C), and `nozzle` / `nozzle_detail` describe that hotend's nozzle (`"0.6 HF"` / `"0.6 mm, hardened steel, high flow"`; `"0.4 2.85mm"` for a TPU285 hotend; null without `nozzle_rack` data), `filament_mm` is the filament diameter the tool takes (2.85 for a TPU285 hotend, else 1.75; null when unknown) and `wrong_filament` that the lane's spool has another diameter in Spoolman; `prep` means a spool is in the slot |
| `health` | `scale_status` |
| `activity[]` | `code`, `dry_run`, `undone`; `action` may also be `scan`, `clear_pending`, `undo`, `spool_loaded` (a lane took the spool, so the service cleared it as next spool on the other printers; for a Bambu slot it also records the assignment, and undo unassigns it and arms the printers again), `sleep` (pending next spools cleared when the station went to sleep), `full_spool`, `archive_spool` and `printer` (a printer reports something to see, e.g. an RFID spool that differs from the scan; `code: printer_notice`) |
| `result` | `code`, `dry_run`, `data` (e.g. sanity figures with `needs_confirm`) |

### 5.3 Actions

| `action` | `args` | Effect |
|---|---|---|
| `lookup` | `spool_id` | Fetch spool from Spoolman → `spool` event |
| `weigh` | `spool_id`, `confirm?` | Stable weight > 50 g → `PUT /spool/{id}/measure` |
| `weigh_load` | `spool_id`, `confirm?` | `weigh` then `load` |
| `load` | `spool_id` | `SET_NEXT_SPOOL_ID` on every printer; track pending |
| `clear_pending` | `printer` | Clear pending next spool on one printer |
| `assign_lane` | `spool_id`, `printer`, `lane` | `SET_SPOOL_ID LANE=… SPOOL_ID=…` |
| `empty_spool` | `spool_id`, `confirm?` | Stable weight → spool and filament `spool_weight`, archive |
| `spool_info` | `spool_id` | Read a spool from Spoolman for the spool popover and card without selecting it: `data` is the `/api/spools/<id>` details (§5.4) with `spoolman_url` for the card's QR code (`SPOOLMAN_WEB_URL`, else Spoolman's own URL with a loopback host replaced by the station's LAN address; left out if it would still be loopback). Refreshes the spool in the catalog (and the selected `spool`) |
| `full_spool` | `spool_id`, `confirm?` | A full spool on the scale: stable weight > 50 g less Spoolman's `initial_weight` → spool `spool_weight`, `used_weight` → 0, and filament `spool_weight` when it has none; `needs_confirm` (`data`: `gross_g`, `net_g`, `tare_g`, `used_g`) when `used_weight` ≥ 1 g or the result is outside 40–500 g; `not_full` when the scale reads less than the initial weight, `invalid_args` without an initial weight. Undoable |
| `archive_spool` | `spool_id`, `archived?` (default true), `confirm?` | Archive or unarchive in Spoolman; archiving a spool still in a lane or pending as next spool answers `needs_confirm` (`data.places`) unless `confirm`. Undoable |
| `undo` | `activity_id` | Revert an undoable activity |
| `set_setting` | `key`, `value` | Persist a setting → `settings` event |
| `set_scan_action` | `action` (`weigh_load`, `weigh`, `load`) | Pick what a scan runs → `scan.action`; in memory only, not logged |
| `cancel_countdown` | — | Cancel a pending scan-mode countdown |
| `dismiss_prompt` | — | Clear `scan.prompt` without saving the weight |
| `clear_spool` | — | Deselect the current spool (`spool` → `null`, scale check reset); keypad Clear / Esc |
| `sleep` | — | Sent by the UI when the screen goes off: `clear_spool`, dismiss any prompt, reset `scan.action` to `weigh_load`, and clear the pending next spool on every printer that has one (recorded as `sleep`, undoable) |
| `sim.scale` / `sim.scan` / `sim.printer` / `sim.spoolman` | see `simcontrol.py` | Drive simulated components (`simctl`) |

`load` and `weigh_load` always target every printer (product plan §4.2 #1,
2026-10-19); the former `target` argument is ignored and the `target`
setting no longer exists (old settings files drop it silently). When a lane's
`spool_id` changes to a spool that another printer still has pending, the
service clears it there (`spool_loaded`). When the sanity check (§6.4) fails, the result is
`{"ok":false,"code":"needs_confirm","message":"…","data":{…}}` and the UI
re-sends with `"confirm":true`. `empty_spool` also answers `needs_confirm`
when the measured weight is far from the known tare. Error `code`s:
`scale_unavailable`, `scale_unstable`, `below_minimum`, `not_found`, `not_full`,
`printer_offline`, `printer_error` (AFC `!!` response), `spoolman_error`,
`needs_confirm`, `invalid_args`, `undo_failed`, `internal_error`;
`writes_disabled` is reserved (writes-off runs succeed as dry runs).

Behaviour notes: `load` and `assign_lane` refuse spools Spoolman reports as
missing but proceed when Spoolman is unreachable (parity with scanning).
`assign_lane` refuses a spool already in another lane of that printer (AFC
would reject it). A scan in `immediate` mode skips saving when the scale has
no qualifying weight or the sanity check fails, but still loads (parity);
an unknown spool aborts the scan.

Version rule: additive changes keep `protocol: 1`; breaking changes bump it
and the UI shows "incompatible service".

### 5.4 Web view (read-only)

`station/web.py` serves the web view (product plan §3.4) on
`STATION_WEB_HOST:STATION_WEB_PORT` (default port 7914):

| Path | Content |
|---|---|
| `/` | `webui/index.html` |
| `/static/…` | `webui/style.css`, `webui/app.js` (no build step, no CDN) |
| `/api/state` | the §5.2 snapshot as JSON |
| `/api/spools/<id>` | one spool for the popover: the §5.2 `spool` fields plus `diameter_mm`, `density`, `extruder_temp`, `bed_temp`, `remaining_length_mm`, `rfid` (a Bambu tag is linked), `lot_nr`, `comment`, `first_used`, `registered` and `spoolman_url` (its Spoolman page); 404 `not_found`, 502 `spoolman_error`, 400 for id 0 |
| `/ws` | WebSocket: `hello` (`read_only: true`), `snapshot`, then the same `event` messages as IPC |

- No actions: anything a viewer sends on `/ws` is ignored.
- `/api/spools/<id>` only reads Spoolman (`GET /spool/<id>`). Answers are
  kept 30 s and viewers asking at once share one request; failures aren't
  kept. It doesn't select the spool or touch the station's state.
- `spoolman_url` is `SPOOLMAN_WEB_URL` (default: `SPOOLMAN_URL` without
  `/api/v1`; none with a simulated Spoolman) + `/spool/show/<id>`, Spoolman's
  own page for the spool. A Spoolman on 127.0.0.1 is linked through the host
  name the viewer opened the page with (`http://spoolstation.home:7912/…`).
- A WebSocket whose `Origin` isn't the page's own host is refused (403), so
  another site's page can't read the state.
- Pages carry a strict `Content-Security-Policy` (`default-src 'self'`);
  `app.js` builds the page with `textContent` only.
- A viewer whose queue fills up gets a fresh snapshot instead of the missed
  events.
- If the port is taken the service logs an error and runs without the web
  view; the touch UI is unaffected.

## 6. Service design notes

### 6.1 Concurrency

Single asyncio event loop. Hardware readers run as tasks (blocking reads via
`loop.add_reader` on Linux). State store emits topic change events to all IPC
clients.

### 6.2 Hardware

- **Scale:** move `decode_report`, unit conversion and HID discovery from
  `dymo-scale-read.py` into `station/scale/dymo.py`; the CLI script imports it
  so `spool-scale-update.sh` keeps working. Poll continuously; publish on
  change, max ~5 Hz. Map every HID status (product plan §6.3), not only
  stable.
- **Scanner:** port the keycode/shift mapping from `usb-qr-scanner-read.sh`
  to python-evdev (`evdev` is a Linux-only dependency). Grab the device
  (`EVIOCGRAB`) so scans don't leak into the console or the UI.
- Linux-only modules are imported lazily so Windows can run `--hardware sim`.

### 6.3 Moonraker

- WebSocket `ws://<host>:<port>/websocket`, JSON-RPC.
- On connect: `server.info`, then the Mainsail printer name
  (`server.database.get_item` namespace `mainsail`, key
  `general.printername`; re-read on every connect and Klippy ready, cached in
  `<state dir>/printer_names.json` so a printer that is off keeps its name;
  a 404 falls back to the configured name); when Klippy is ready, `printer.objects.list`
  then `printer.objects.subscribe` with `AFC`, every `AFC_stepper <lane>` or
  `AFC_lane <lane>` object (lane order from `AFC.lanes`), `print_stats`,
  `display_status`; handle `notify_status_update`,
  `notify_klippy_ready/disconnected/shutdown`, `notify_gcode_response`.
- Commands via `printer.gcode.script`; `!! …` responses received while the
  command runs are treated as errors (AFC logs errors instead of raising).
- Pending next spool is not in AFC status: set on `SET_NEXT_SPOOL_ID`, confirm
  from `notify_gcode_response` `Spool ID set for next load: '<id>'` or
  `Spool ID '<old>' being overwritten for next load: '<id>'` (from any
  sender), clear when a lane's `spool_id` changes to that ID, on
  `clear_pending` (`SET_NEXT_SPOOL_ID` without `SPOOL_ID`) or whenever the
  printer goes offline (Moonraker unreachable, Klippy shutdown, disconnect
  or not ready): that usually means a shutdown or reboot, which drops AFC's
  pending spool. It is not restored on reconnect.
- Reconnect with backoff (1 s → 30 s); mark printer offline meanwhile.

### 6.4 Rules

- Weigh accepts only `stable` readings > `SCALE_MINIMUM_WEIGHT_GRAMS` (50).
- Sanity check: expected gross = spool `spool_weight` (fallback filament
  `spool_weight`, then vendor `empty_spool_weight`, as Spoolman resolves it)
  + `remaining_weight`; require confirmation when
  `|measured − expected| > max(sanity_threshold_g, sanity_threshold_pct% of expected)`.
  Skip the check if no tare is known, but flag "tare unknown".
- Undo records store previous values: `used_weight` (and `initial_weight` when
  Spoolman reset it) for weigh, previous lane `spool_id` (assign), previous
  pending ID (load/clear), previous `spool_weight`, `used_weight` and
  `archived` plus the filament's previous `spool_weight` (empty spool).
  Undo runs the inverse steps newest first. Only
  entries recorded under the current write mode can be undone.
- Scan handling by `scan_mode`, running the picked `scan.action`
  (product plan §5.1, user 2026-11-26):
  - `immediate`: run it at once. `weigh_load` is today's behaviour — weigh
    if a qualifying weight is present, then load to every printer (logged
    as `scan`). `weigh` only weighs (logged as `weigh`; a scale problem is
    logged as a failed `weigh`, a suspicious weight sets `scan.prompt`).
    `load` only loads (logged as `load`).
  - `countdown`: fill the ID, run that action after 5 s unless cancelled.
  - `fill`: fill the ID and look it up only.
- Audio cues as today: `weigh` when a weight is saved, `success`, `error`.

### 6.5 Provisional defaults

Open questions in the product plan get these defaults, implemented as
settings so they can change without code edits:

| Setting | Default |
|---|---|
| `scan_mode` | `immediate` (parity with today) |
| `theme` | `dark` |
| Sanity threshold | 50 g or 10%, whichever is larger |
| `low_stock_g` | 100 |
| `undo_depth` | 20 |
| Idle | dim 120 s, blank 300 s (blank = sleep: deselect, clear next spools, scans back to Weigh + Load) |
| Empty spool minimum weight | > 10 g stable |

### 6.6 Bambuddy

Product plan §6.4 has the endpoints and decided behaviour. Implementation
(`station/bambuddy.py`, `BambuddyClient`; both clients satisfy
`station/printer_client.py` `PrinterClient`):

- Connect: mint a ws-token (`POST /auth/ws-token`, `X-API-Key`), open
  `/api/v1/ws`, then seed from `GET /printers/{id}/status` and
  `GET …/slot-assignments/all?printer_id=`; `printer_status` messages (same
  dict as the status route) are filtered by `printer_id`. A ping every 30 s
  keeps the socket alive; any failure reconnects with backoff and a fresh
  token. The first status after (re)connect only primes slot presence, so a
  reconnect never looks like an insertion.
- Presence per slot is Bambuddy's `exists` bit (else `state` 9/10 = empty),
  ported from `ams_slot_presence.spool_present`. An empty → filled edge with a
  spool armed starts the insertion handler (about 3 s settle for Bambuddy's
  RFID match, then re-read the assignments). The station's own assignments
  are remembered so the resulting `spool_assignment_changed` is not reported
  twice; an assignment made elsewhere (Bambuddy UI, RFID match) for a filled
  slot is reported as `LaneLoad` like AFC loading a lane.
- `data.connected == false` → `off` (printer switched off); Bambuddy
  unreachable → offline. Both disarm.
- An RFID spool counts as Bambuddy's match only when the slot's assigned
  spool carries the tray's tag (Spoolman `extra.tag`, a JSON-encoded
  `tray_uuid`). Bambuddy keeps a slot's assignment for 120 s after the slot
  empties, so any other assignment there belongs to the previous spool: the
  tag is linked to the armed spool and the armed spool assigned. A slot
  whose assigned spool has a known tag other than the tray's shows no spool
  (the tray's own material and colour), and gets no weight.
- A slot is checked `settings_check_s` after the station assigns it (its
  tray colour against the spool's). It is marked settings-pending only if
  the settings didn't land while the printer prints; idle, it is resent
  once, then a notice.
- Settings-pending slots are re-sent once when the print ends (state leaves
  RUNNING/PREPARE/SLICING/PAUSE); the same edge refreshes every assigned
  spool in the catalog right away and again 30 s later, after Bambuddy has
  charged the usage.
- Simulator: `station/sim/bambuddy.py` (REST + websocket, API key and token
  checks, move, archived check, refuse-while-printing, 120 s auto-unassign,
  RFID match and `unknown_tag`, tag 409). Fixture
  `station/sim/fixtures/bambuddy/hotel.json` (placeholder printer Hotel /
  "Heron"); `--printers sim` starts it when `PRINTERS` has a bambuddy entry.
  `simctl printer hotel --insert 3H-4 [--rfid …] / --eject / --power-off /
  --tool 3H-2 / --print RUNNING`.
- `scripts/capture-fixtures.py --bambuddy [--bambuddy-ws-seconds N]` records
  status, assignments and the websocket read-only, scrubbed by
  `scrub_capture` (no serials, IPs, tokens, access codes, real tag IDs, file
  names or names); `tests/test_placeholder_hosts.py` rejects `bb_…` API keys,
  `BAMBU_ACCESS_CODE=` values that look like a code and quoted serial/access-code/IP
  fields in tracked files.

### 6.7 Remaining weight on a Bambu printer (MQTT)

Product plan §6.4. Bambuddy 1.3.1 sends `ams_filament_setting` for a slot
assignment but not the weight, and API keys never see the access code, so
the station sends it itself (`station/bambu_mqtt.py`):

- Command (from Bambu Studio's `DevFilaSystem::CtrlSetFilamentWeight`):
  `{"print": {"command": "set_filament_weight", "sequence_id", "ams_id": 32,
  "slot_id": n, "total": g, "remain": g, "src_id": 1}}` on
  `device/<serial>/request`; the reply (`result: "success"`) comes on
  `device/<serial>/report`. Limits 1–10000 g, remain ≤ total, and remain ≤
  1000 g on an RFID tray (Bambu Studio allows RFID edits only where the
  printer profile says `support_filament_remain_edit_rfid`; the H3C's
  `N10.json` does). The printer then reports `remain` = ⌊remain × 100 /
  total⌋.
- `MqttWeightSender`: one TLS connection per command (port 8883, user
  `bblp`, the access code; self-signed certificate not verified), so it
  never holds one of the printer's MQTT connections. Host and serial come
  from Bambuddy's `GET /printers/` when the client connects.
- `BambuddyClient._reconcile_weights`: for each present, assigned slot
  (RFID or not) without pending settings, `total` = Spoolman's initial
  weight and `remain` = its remaining grams (RFID: at most 1000 g); sent
  when the tray's `remain` % differs.
  Only while the printer is idle and online; a slot is held for
  `settings_check_s` after its assignment or presence changes (settings
  first, like Bambu Studio), and every slot for `usage_refresh_s +
  settings_check_s` after a print ends (Spoolman learns the usage later).
  Sends go one at a time and are checked again just before they go out, so
  a slot that changed meanwhile never gets the old spool's grams. A value
  the printer accepted is not sent again until Spoolman's grams change or
  the spool is taken out (the printer forgets the weight then; the
  printer's own count-down is never fought); a failed send is retried after
  5 minutes. Runs on status pushes and catalog updates, so a weigh or a
  print's usage reaches the printer.
- Simulator: `SimWeightSender` sets the tray's `remain` in `SimBambuddy`
  (`weights` records the commands).

## 7. UI design notes

- C++20 on LVGL's C API, LVGL **v9.6.0** pinned via CMake `FetchContent`;
  nlohmann/json and doctest pinned the same way. Use LVGL v9 APIs only.
- Backends chosen by `-DSTATION_UI_BACKEND=`:
  - `windows`: LVGL Windows driver (`LV_USE_WINDOWS`,
    `lv_windows_create_display`, `lv_windows_acquire_pointer_indev`) — no SDL
    needed.
  - `sdl`: `LV_USE_SDL` (Linux/WSL desktop, optional).
  - `drm`: `LV_USE_LINUX_DRM` + `LV_USE_EVDEV` on spoolpi (card path and touch
    event device configurable; confirm in panel bring-up).
- Window/display fixed at 800×480; 32-bit colour
  (`LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888`).
- Single thread: poll the IPC socket from an `lv_timer` (non-blocking, ~20 ms);
  reconnect every 2 s and show "service offline" until connected. The Windows
  driver runs its message loop on a second thread, so the `windows` backend
  uses `LV_USE_OS LV_OS_WINDOWS` (required by `LV_USE_WINDOWS`).
- Widgets are refreshed from the model by topic bitmask (no observer subjects
  were needed).
- Fonts: Montserrat 12/14/16/18/22/28/48 (48 for filament weight); LVGL symbols
  for icons, plus `ui/src/fonts/station_icons_22.c` (the Font Awesome printer
  glyph, generated with `lv_font_conv`; regenerate command in its header).
  The built-in fonts are ASCII + U+00B0 + U+2022 + symbols only;
  `display_text()` maps anything else.
- Theme: default theme extended with custom styles; minimum touch target
  64 px; pressed and `CHECKED` state styles. Filament tiles use the Spoolman
  colours (a diagonal gradient for multi-colour spools,
  `LV_GRADIENT_MAX_STOPS 4` with complex SW gradients) and draw text and
  rings in white or near-black by WCAG contrast (`view_model.cpp`).
  Changing the `theme` setting rebuilds the widget tree.
- In the simulator, PC keyboard digits open the keypad sheet;
  Backspace/Enter/Esc edit, look up or clear (keypad indev bound to a
  private group; buttons stay out of the default group).
- Snapshot mode: `station-ui --snapshot <dir> --state <file.json>` renders the
  screens listed in the sample (`ui/samples/*.json`, generated by
  `scripts/make-ui-samples.py` from the simulated service) to PNG without a
  service; `--connect` uses the running service instead, and `--script` runs
  taps, keys, protocol requests and shots (`ui/scripts/tour.script`). Works in
  every backend build (headless display + virtual pointer); CTest renders all
  samples.
- Layout and screens: product plan §5.

## 8. Tasks

Task IDs are referenced in commits (e.g. `S3: IPC server`). Do tasks in order
within a phase unless noted. Each task ends with tests/build passing.

### W — Windows environment

- [x] **W1** Install toolchain (§2).
- [x] **W2** Clone fork, check out `touch-ui`, create venv.
- [x] **W3** `pytest` runs (no tests yet is fine).

### R — Repository scaffolding

- [x] **R1** Create layout (§3), `pyproject.toml` (deps: `aiohttp`; extras
  `dev`: `pytest`, `pytest-asyncio`; `linux`: `evdev`), `.gitignore` for
  `.venv/`, `ui/build*/`, `__pycache__/`, update `config.env.example` with new
  keys (§4).
- [x] **R2** Move DYMO decoding into `station/scale/dymo.py`;
  `dymo-scale-read.py` imports it with identical CLI and output. Tests for
  grams, ounces, negative exponent, short report, every status byte.
- [x] **R3** `station/qr.py` port of `extract_spool_id` with tests:
  `web+spoolman:s-97`, `WEB+SPOOLMAN:S-97`, URL `/spool/show/97`,
  uppercase URL, non-numeric rejected.
- [x] **R4** `scripts/capture-fixtures.py`: save AFC, `AFC_stepper` lanes,
  `print_stats`, `display_status` for both printers and three Spoolman spools
  (normal, low stock, archived) into `station/sim/fixtures/`. Run once from
  Windows over LAN and commit the fixtures.
  *Captured read-only on 2026-10-14 into `station/sim/fixtures/captured/`
  (both printers; spools 46, 61, 70, 84, 18, 32, 99 in lanes, 31 low stock,
  2 archived). The synthetic fixtures stay the default for deterministic
  tests; `--sim-fixtures station/sim/fixtures/captured` runs the simulators
  on the real data, and `tests/test_captured_fixtures.py` is a contract test.*

### S — Station service

- [x] **S1** `config.py`: parse `config.env` (`KEY="value"`), env overrides,
  CLI flags (§4); Windows-safe paths (`%LOCALAPPDATA%\spool-station`,
  Linux `~/.local/state/spool-station`).
- [x] **S2** `state.py`: typed state (dataclasses) matching §5.2, topic change
  notifications.
- [x] **S3** `ipc.py`: protocol v1 server (§5) with tests using an asyncio
  client (hello → snapshot → event → request/result, malformed line
  handling, multiple clients).
- [x] **S4** Scale: `sim.py` + `hidraw.py` (Linux), status mapping, change
  publishing.
- [x] **S5** Scanner: `sim.py` + `evdev_reader.py` (Linux, grab, keymap with
  shift).
- [x] **S6** `spoolman.py`: get spool, measure, patch; writes guard; tests
  with mocked HTTP.
- [x] **S7** `moonraker.py` + `sim/printers.py`: subscribe, status merge,
  reconnect, G-code with writes guard, pending tracking (§6.3); tests with a
  fake WebSocket server.
- [x] **S8** `actions.py` + `activity.py`: `lookup`, `weigh`, `weigh_load`,
  `load` with rules (§6.4), result codes, activity log persistence.
- [x] **S9** Scan handling in `immediate` mode at parity with
  `usb-qr-scanner-read.sh`; audio cues via `audio.py`.
- [x] **S10** `simctl.py` (§4).
- [x] **S11** `python -m station` on Windows with `--hardware sim --printers sim`
  and with `--printers live --writes off`; documented in README.
  *Both verified (2026-10-14); see §10.*

### U — UI

- [x] **U1** `ui/` CMake project, `CMakePresets.json` (`windows`, `sdl`, `pi`),
  LVGL v9.6.0 + nlohmann/json + doctest via FetchContent, `lv_conf.h`,
  `platform_windows.cpp`; 800×480 window opens. Build:
  `cmake --preset windows` then `cmake --build --preset windows`.
- [x] **U2** `theme.cpp`: dark theme (light variant behind a setting), fonts,
  shared styles.
- [x] **U3** `ipc_client.cpp` + `model.cpp`: connect, parse hello/snapshot/events,
  send requests, reconnect, "service offline" overlay.
- [x] **U4** Main screen (product plan §5.1): header with health dots and tabs,
  scale tile, numpad, spool card, target selector, Weigh / Weigh + Load / Load,
  result banner with Undo.
- [x] **U5** Printers screen (§5.2): two cards, lanes, pending + Clear, tap lane
  → assign dialog.
- [x] **U6** Log screen (§5.3) with Undo.
- [x] **U7** Settings screen (§5.4) wired to `set_setting`.
- [x] **U8** Snapshot mode (§7) and a sample state file per screen.
- [x] **U9** `platform_drm.cpp` (DRM + evdev); builds on spoolpi via the `pi`
  preset; snapshot mode runs there.
  *Built on spoolpi (arm64) on 2026-10-15; 13/13 CTest and snapshot mode run
  there, and the UI drives the panel (see P5).*
- [x] **U10** Station screen re-layout (product plan §5, decided
  2026-10-15): side rail with one status line, top spool box (filament tile
  with remaining ring, tap → keypad sheet), printer cards as the Load target
  with filament-coloured lane tiles, More menu, action bar. Service adds
  lane `remaining_pct`/`colors`, spool `colors` and multi-printer targets.
  *Done 2026-10-15; replaces the header, numpad, scale tile, spool card and
  target selector widgets; see §10. Printer selection removed 2026-10-19
  (F11).*
- [x] **U11** Taller station tiles (product plan §5.1, user 2026-11-21): no
  "PRINTERS · Load sets…" line, a 46 px action bar; compact rows 107 px with
  the tool (and Bambu nozzle) above a 38 px ring; two-printer tiles grow with
  their content centred.
  *Done 2026-11-21; screenshots of `three`, `main` and `three_off`.*

### F — Features (service + UI)

- [x] **F1** Target selection + pending tracking + `clear_pending` (#1). First
  check AFC source (`SET_NEXT_SPOOL_ID` in AFC-Klipper-Add-On) for how to
  clear; record the syntax in the product plan §6.1.
  *Target selection replaced by F11 (2026-10-19).*
- [x] **F2** Look-up card fields (#2).
- [x] **F3** Assign to lane (#3); confirm `SET_SPOOL_ID` syntax in AFC source;
  undo restores previous lane spool.
- [x] **F4** Empty spool (#5): stable > 10 g → `PATCH spool_weight`,
  `remaining_weight: 0`, `archived: true`; undo restores.
  *2026-10-15: also sets the filament's default `spool_weight`
  (`PATCH /filament/{id}`, skipped when already equal); undo restores the
  previous filament value, including unset (product plan §7).*
- [x] **F5** Sanity check + confirm dialog (#6).
- [x] **F6** Undo for all undoable actions (#7).
- [x] **F7** Scan modes `immediate` / `countdown` / `fill` with countdown
  overlay and Cancel (#8).
- [x] **F8** Low-stock highlighting (#9).
- [x] **F9** Health indicators incl. scale status text (#10).
- [x] **F10** Idle dim/blank + wake on touch, scan, scale change (#11); dim
  only if `/sys/class/backlight` exists, otherwise black overlay.
- [x] **F11** Next spool always on both printers (product plan §4.2 #1,
  2026-10-19): remove the `target` setting/argument and the printer-card
  toggle; when a lane takes a spool, clear it as next spool on the other
  printers (`spool_loaded`); when the screen goes off, the UI sends `sleep`
  (deselect the spool, clear every pending next spool).
  *Done 2026-10-19; unit, service and UI end-to-end tests.*
- [x] **F12** Printer names and order (product plan §5.1, 2026-10-19): show
  each printer's Mainsail name (`display_name`) on the cards, the Printers
  screen, the assign dialog, the status line and in result messages; card
  order follows `PRINTERS`.
  *Done 2026-10-19; unit and UI model tests, screenshots.*
- [x] **F13** Read-only web view (product plan §3.4, 2026-11-21): the service
  serves a page with the touch UI's content on port 7914 (§5.4).
  *Done 2026-11-21; tests `test_web.py`, `test_config.py`; screenshots of
  desktop, phone, light theme, errors and offline against the simulators.*
- [x] **F14** Scan action selector (product plan §5.1, user 2026-11-26):
  Weigh / Load / Weigh + Load on the station screen pick what a scan (and a
  countdown) runs (`set_scan_action`, `scan.action`), Weigh + Load by
  default and again after `sleep`; More → "<action> now" runs it on the
  selected spool; the web view shows "On scan: …".
  *Done 2026-11-26; tests `test_scanflow.py`, `test_actions.py`,
  `test_ui_e2e.py` (Load picked, run from More, reset by sleep),
  `test_model.cpp`; tour and screenshots updated.*
- [x] **F15** Web view on a desktop (product plan §3.4, user 2026-11-27):
  lanes and slots as tiles, the H3C's nine in one row below the Vorons
  (3×3 on a phone); a spool popover with Spoolman details and an "Open in
  Spoolman" link from `/api/spools/<id>` (§5.4); `SPOOLMAN_WEB_URL`.
  *Done 2026-11-27; tests `test_web.py` (details, shared and cached reads,
  errors, links, no state change), `test_config.py`; screenshots of desktop,
  laptop (light, pinned), phone and live.*
- [x] **F16** Spool popover and card (product plan §5.1, §4.2 #12–14, user
  2026-12-28): tapping a station tile opens the popover (`spool_info`);
  More… opens the card with a QR code to Spoolman, also from the top box's
  tile and More → Spool details…; **Weigh full spool** (`full_spool`) and
  **Archive** / **Unarchive** (`archive_spool`), both undoable.
  *Done 2026-12-28; tests `test_actions.py` (spool_info, LAN link, full
  spool, its checks, archive and undo), `test_web.py`, `test_format.cpp`,
  `test_view_model.cpp`, `test_model.cpp`, `test_ui_e2e.py` (weigh full
  through both confirmations; popover toggle, archive and undo); sample
  screenshots of the popover above, beside and below a tile, an empty lane,
  and the card.*
- [x] **F17** Filament-first station header (product plan §5.1, option C,
  2026-12-30): show `scale.net_g` beside the gross reading and selected
  spool's tare; distinguish the saved amount and show `scale.delta_g`
  with the service's check. No changes to IPC or weighing rules.
  *Tested in `test_view_model.cpp` and simulator snapshots, including
  unknown tare, motion, below-tare readings, zero filament and warnings.*

### P — spoolpi deployment

- [x] **P1** `scripts/install-spoolpi.sh`: apt deps (`build-essential cmake
  ninja-build pkg-config libdrm-dev libevdev-dev python3-venv python3-dev`),
  venv at `~/afc-spool-scan/.venv`, `pip install -e ".[linux]"`, build UI with
  the `pi` preset. Idempotent; `--update` skips apt.
  *Run on spoolpi 2026-10-15 in a separate clone `~/afc-spool-scan-touch`
  (production checkout untouched): 6 m 48 s first run, 10.6 s `--update`
  re-run with nothing to rebuild. See §10.*
- [x] **P2** `systemd/spool-station.service` (user service, like the current
  scanner service) and `spool-station-ui.service`. UI needs DRM master and
  `/dev/input` access as `pi` (groups `video`, `render`, `input`);
  verify whether a user service can hold DRM master or a system service with
  `User=` is required; disable the tty1 getty/console cursor if they
  interfere.
  *Verified at cutover 2026-10-15: as a user service the UI is DRM master of
  `card1` (uid 1000); no system service needed; the tty1 getty does not
  interfere. Rollback documented in `systemd/README.md` (`disable` removes
  the unit link, so re-enable by full path).*
- [x] **P3** `scripts/deploy-spoolpi.ps1`: from Windows, push the branch, then
  `ssh pi@192.0.2.10` to `git pull --ff-only fork touch-ui`,
  run `install-spoolpi.sh --update` and restart services.
  *Used for the cutover deploy 2026-10-15 (push, pull, venv, UI build,
  `try-restart`). Fixed first: Windows PowerShell 5.1 aborted on `git fetch`
  stderr. Host and user come from the git-ignored `deploy.env` (see
  `deploy.env.example`) or `-TargetHost` / `-User`.*
- [x] **P4** Cutover: add `PRINTERS`/`STATION_*` keys to spoolpi's
  `config.env`; disable `usb-qr-scanner.service`, enable
  `spool-station.service`; verify a real scan at parity. Rollback: disable
  `spool-station.service`, re-enable `usb-qr-scanner.service`.
  *Cut over 2026-10-15 10:27 (config backup
  `~/afc-spool-scan.config.env.bak-20261015`). Pre-flight with the
  production config (writes off) and post-switch checks passed. Parity
  confirmed by the user at 10:45: a scan of spool 46 on the scale saved
  992.2 g and set the next spool on both printers; Weigh, Load and Undo from
  the panel also worked (see §10).*
- [x] **P5** Panel bring-up (product plan Phase 0) when the panel is
  connected: DRM connector, touch device, backlight, rotation; then enable
  `spool-station-ui.service`.
  *2026-10-14 read-only inspection: DSI-1 on `/dev/dri/card1`, touch at
  `/dev/input/by-path/platform-fe205000.i2c-event`, backlight
  `/sys/class/backlight/10-0045` (product plan §2.1). spoolpi lacks
  `libdrm-dev`, `libevdev-dev` and `python3-dev` (P1 installs them); its
  checkout is still at `c58d3bb`. 2026-10-15: the UI ran on the panel from
  `~/afc-spool-scan-touch` against a simulated service — DRM master on
  `card1`, primary plane scanning out an 800×480 XR24 framebuffer allocated
  by `station-ui`, touch device open (axes 0–799 × 0–479, no calibration),
  backlight dim to 25% (63/255), blank (0) and wake on a scale change
  verified. Tap test by the user: touch aligned in landscape, touch wakes
  the screen. `spool-station-ui.service` enabled at the cutover.*

### B — Bambu H3C via Bambuddy (product plan §6.4, decided 2026-11-15)

- [x] **B0** Backup before the change: branch `touch-ui-pre-h3c` and tag
  `pre-h3c` at b8b6c58 on the fork; spoolpi's `config.env` and running
  commit copied to `~/.local/state/spool-station/*.pre-h3c`. Rollback: §10.
- [x] **B1** Layout mockups for three printers (station A/B/C, Printers
  P1/P2); user chose C and P1.
- [x] **B2** `printer_client.py`: `PrinterClient` protocol, neutral
  `PrinterOffline`/`PrinterCommandError`/`CommandResult` (`GcodeResult`
  alias), `LaneLoad`, `PrinterNotice`; `PrinterManager` builds a client per
  `PrinterConfig.kind`. Existing tests unchanged.
- [x] **B3** Config: `Name=bambuddy:<id>`, `BAMBUDDY_URL`,
  `BAMBUDDY_API_KEY[_FILE]`, `BAMBUDDY_WRITES` / `--bambuddy-writes`.
- [x] **B4** Simulator, fixture and `simctl` controls (§6.6).
- [x] **B5** `BambuddyClient` read side: status, slots, assignments, names,
  off vs offline, HMS errors, catalog material/grams.
- [x] **B6** Write side: arm/disarm, insertion → assign, RFID match /
  learn / 409, settings pending + resend after the print, assign/unassign a
  slot, dry runs, second write guard.
- [x] **B7** Actions: Load skips `off` printers, `spool_loaded` with the
  assignment and undo, `printer` notices; tests `test_bambuddy.py`,
  `test_actions_bambuddy.py`.
- [x] **B8** UI: `kind`, `off`, `settings_pending`, compact two-row station
  cards, three-column Printers screen with the slot grid, assign dialog for
  nine slots, kind-aware wording; samples `three`, `three_off`.
- [x] **B9** Read-only capture script for Bambuddy with scrubbing;
  placeholder guard for API keys and device secrets.
- [x] **B10** Rollout on spoolpi: deploy with `BAMBUDDY_WRITES=off` and
  `Hotel=bambuddy:1` appended to `PRINTERS`, watch the dry-run log, capture
  fixtures, then writes on and the acceptance test (product plan §6.4).
  *2026-11-16: deployed read-only (writes off), live status and all nine
  slots shown correctly; read-only capture committed as
  `station/sim/fixtures/captured/bambuddy/hotel.json` (+ `.ws.jsonl`) and
  replayed by `tests/test_captured_fixtures.py`. Remaining: writes on and
  the acceptance test with the user at the printer.*
  *2026-11-18: writes on since 2026-11-16; untagged loads into an empty
  slot while idle passed (#78, #34, #41, #59). Known RFID spool during a
  print passed (#18 into 3H-7). An RFID spool with an unknown tag (#19) put
  into 3H-7 within 120 s of #18 coming out was refused as "holds #18
  (RFID)": Bambuddy's held assignment was taken for an RFID match. Fixed by
  comparing the assigned spool's tag with the tray's (bcaa744). Redone at
  23:09, it passed: "assigned #19 to H3C 3H-7 (RFID tag learned)". During
  that print the H3C also took 3H-7's settings, so a slot is now marked
  pending only after checking that its settings didn't land. The rest of the
  acceptance list (session file `h3c-acceptance-tests.md`) is still to run.*
  *2026-11-19: B1 passed (#83 into 3H-8 during a print; the H3C took the
  settings, no Pending). B2 passed (usage charged by tag about 1.5 s after
  the end; grams and the H3C's % matched). A2 and A7 passed. A4 failed: 3H-8
  still held #83 from the night's prints, and undo restored that leftover
  assignment instead of clearing the slot. An insertion now records no
  previous assignment, so undo always clears the slot (c5840a9); redone, it
  passed. A5 passed: Assign, then Undo of that entry, removed the
  assignment in Bambuddy. A6 passed: #84 weighed 411 g and was back in 3H-4
  within 2 minutes; the H3C showed 41 %. A8 passed: with the H3C off, Load
  set the next spool on the Vorons only, without an error; after power-on
  all nine slots came back with their tags, and every slot's % matched
  Spoolman. Acceptance test complete.*
  *2026-11-19, later: the Pi's Bambuddy updated to #3586 with its tag check
  (825b265 on 1.3.1). #41 (tag not in Spoolman) went into 3H-9 while
  Bambuddy still held #18 there: Bambuddy sent no weight, but the station
  showed the slot as #18. A slot whose assigned spool has another tag now
  shows no spool.*
- [x] **B11** Remaining weight on the H3C (open question 14): station sends
  `set_filament_weight` over MQTT (§6.7, `BAMBU_ACCESS_CODE`); Bambuddy issue
  and PR to send it with slot assignments.
  *2026-11-16: station side live (f73ba12). The access code is in
  `~/.config/spool-station/bambu.env` (0600) on spoolpi, copied from
  Bambuddy's database. The four untagged slots went from `remain: -1` to
  Spoolman's grams (969 → 96 %, 785 → 78 %, 340 → 34 %, 870 → 87 %). RFID
  slots were left alone and Spoolman was unchanged. RFID slots synced too
  (3a66f6a, user's choice): #81 33 → 37 %, #18 100 → 50 %, #13 100 → 86 %,
  all accepted. Upstream: maziggy/bambuddy#3585 (issue) and
  maziggy/bambuddy#3586 (PR) send it on slot assignment and reinsertion,
  gated on the model's capability flags, RFID clamped to 1000 g. Once that
  ships, both send the same grams on assignment (harmless); the station's
  sender still covers weighs and post-print usage.*
- [x] **B12** H3C tool and nozzle on every slot (product plan §5.1, §5.2,
  2026-11-21): slot k is tool `T{k+1}` (lane `map`), its hotend's nozzle from
  Bambuddy's `nozzle_rack` (`nozzle`, `nozzle_detail`); station tiles,
  Printers grid, assign dialog and web view show them.
  *Done 2026-11-21; tests in `test_bambuddy.py` and on the captured H3C
  fixture (all 0.4, 3H-8's hotend `HT01`). 2026-11-22: numbered T1–T9
  (user).*
- [x] **B13** Filament size per H3C tool (product plan §5.2, user
  2026-11-22): `HT01` is Bambu Studio's "TPU285" hotend (2.85 mm). Lanes
  carry `filament_mm` and `wrong_filament`; an armed spool of another
  Spoolman `diameter` is not assigned on insertion (notice, stays armed) and
  `assign_lane` refuses it; tiles flag SIZE.
  *Done 2026-11-22; tests `test_actions_bambuddy.py` (the live case: 1.75 mm
  #97 into 3H-8), `test_bambuddy.py`; the simulator's 3H-8 has the TPU285
  hotend and a 2.85 mm TPU spool (#106).*

### C — Continuous integration (optional)

- [x] **C1** GitHub Actions: `pytest` on Ubuntu and Windows; build UI with
  `sdl` on Ubuntu and `windows` on Windows.
  *`.github/workflows/ci.yml` (also `headless` + UI end-to-end and the `pi`
  build); green since 2026-10-14, see §10.*

## 9. Definition of done (per task)

- Tests and builds pass on Windows; Linux-only code paths covered by tests
  with fakes.
- No real Spoolman writes or G-code sent unless deliberately run with
  `--writes on`.
- Existing scripts unaffected (until P4).
- Checkbox ticked here; decisions/answers recorded in the product plan.

## 10. Notes and findings

Append dated notes here (verified API details, gotchas, measurements).

- 2026-10-13: spoolpi already has `cmake`, `ninja` and `gcc` installed (also
  `mingw-w64`, not needed for this plan).
- 2026-10-13 (W1): Windows toolchain was already installed: Git
  2.53.0.windows.4, Python 3.13.7 (`py -3.13`), CMake 3.29.2, Visual Studio
  2022 Community 17.14 with MSVC 19.44.35217.0 and Windows SDK 10.0.26100.0.
  CMake on PATH comes from `C:\Strawberry\c\bin` and supports the
  `Visual Studio 17 2022` generator. An isolated x64 C11 smoke project
  configured, built and passed CTest, including Windows SDK, Winsock,
  User32 and GDI linkage, without network or hardware access.
- 2026-10-13 (W1): Python did not have pytest installed. Ran pytest 9.1.1
  in a temporary Python 3.13 venv: zero tests collected (exit 5), expected
  before R1 adds the test layout. Removed the temporary validation files;
  the repository venv and development dependencies remain W2/R1 work.
- 2026-10-13: AFC v1.1.0 source (`extras/AFC_spool.py`): `SET_NEXT_SPOOL_ID`
  without `SPOOL_ID` clears the pending spool; replies are
  `Spool ID set for next load: '<id>'` or
  `Spool ID '<old>' being overwritten for next load: '<id>'` (`'None'` when
  cleared). `SET_SPOOL_ID LANE=<lane> SPOOL_ID=` clears a lane unless the lane
  has `remember_spool`. `SET_SPOOL_ID` refuses a spool already in another
  lane and AFC errors are `!! …` lines via `notify_gcode_response`, not RPC
  errors. Box Turtle lanes are `AFC_stepper <lane>` objects (other units use
  `AFC_lane <lane>`); `AFC.message` is a `{message, type}` queue popped on
  each status read. `filament_status`: `Ready`, `In Tool`, `Prep`,
  `Not Ready`; lane `status`: `None`, `Loaded`, `Tool Loaded`, ….
- 2026-10-13: Spoolman `PUT /spool/{id}/measure` resolves tare as spool
  `spool_weight` → filament `spool_weight` → vendor `empty_spool_weight`
  (else 0); initial weight as spool then filament `weight` (400 "Initial
  weight is not set." if neither). A measurement above initial + tare resets
  `initial_weight` and sets `used_weight` 0, so weigh undo also restores
  `initial_weight`. `PATCH` rejects `used_weight` together with
  `remaining_weight`.
- 2026-10-13: LVGL v9.6.0 moved public headers to `include/lvgl/`; CMake
  takes `LV_BUILD_CONF_PATH` and the `CONFIG_LV_*` cache variables and would
  otherwise fetch into `ui/.deps` (we set `FETCHCONTENT_BASE_DIR` to the build
  tree). `LV_COLOR_DEPTH` is deprecated: its `#warning` is a hard error in
  MSVC C, so use `LV_COLOR_FORMAT_DEFAULT`. `lv_obj_add_flag/remove_flag` are
  deprecated in favour of `lv_obj_set_hidden()`, `lv_obj_set_clickable()` etc.
  `LV_USE_WINDOWS` requires `LV_USE_OS LV_OS_WINDOWS`; `lv_init()` installs the
  Windows tick and exits the process when the last window closes.
  `LV_LABEL_LONG_MODE_DOTS` only truncates with a fixed label height. The
  Windows keypad delivers characters from `WM_CHAR` only. Closing the window
  deletes the display and every widget (`LV_EVENT_DELETE` on the display)
  up to 200 ms before the driver calls `exit(0)`; the app stops polling at
  that event (2026-10-14 fix for a use-after-free seen as `lv_layer_sys`
  warnings on close).
- 2026-10-13: Pinned UI dependencies (SHA-256 in `ui/CMakeLists.txt`): LVGL
  v9.6.0 tarball (111 MB), nlohmann/json v3.12.0, doctest v2.5.3. A clean
  configure verified the downloads. Full Windows build of LVGL + UI takes a few
  minutes with MSVC; the UI compiles warning-free at `/W4`.
- 2026-10-13: Verified on Windows with simulated everything: 171 pytest tests
  (service, sims, IPC, scan modes, undo, simctl, capture script, UI
  end-to-end), 13 CTest tests (unit + snapshot of every sample), the Windows
  simulator window (800×480 client area; mouse and keyboard checked by posting
  window messages), and the scripted tour `ui/scripts/tour.script` against
  `python -m station --hardware sim --printers sim --spoolman sim`. No live
  Moonraker or Spoolman calls were made and nothing on spoolpi was changed.
- 2026-10-13 (code review fixes): IPC request tasks belong to the server, so a
  UI disconnect or restart never aborts a half-done write (the result is just
  dropped). Activity entries record the write mode
  (`printers=<sim|live>:<w|ro>,spoolman=…`); entries from another mode are not
  undoable, and an undo whose steps were dry runs is reported as a dry run and
  does not mark the entry undone. G-code timeouts (10 s, e.g. while Klipper
  heats) are `printer_error` "may still apply" results that are recorded with
  their undo step. The UI's "Save anyway" re-sends the original spool ID and
  target, and keys are ignored while a dialog is open.
- 2026-10-14 (S11, R4): Read-only live run from the Windows PC:
  `SPOOLMAN_URL=http://192.0.2.10:7912/api/v1 python -m station --hardware
  sim --printers live --spoolman live --writes off`. Moonraker on both printers
  accepts the WebSocket from the LAN without an API key; both subscribe and
  report AFC Idle, `current_load` lane4, 4 Box Turtle lanes (`AFC_stepper`).
  All 99 Spoolman spools are reachable (23 archived, all with a known tare,
  none multi-colour). Weigh, Weigh + Load, Load and Clear returned dry runs;
  Moonraker's `/server/gcode_store` gained no entries on either printer and
  spool 99 was unchanged in Spoolman (checked with GET before and after).
- 2026-10-14: Real data differs from the synthetic fixtures in ways the UI must
  handle: 21 filament names contain U+2122 (™) and 15 contain U+00A0
  (no-break space), which the built-in Montserrat fonts (ASCII, U+00B0,
  U+2022, symbols) render as boxes, so the UI maps all label text through
  `display_text()`. A loaded but untagged lane (Kilo lane2) reports
  `spool_id: null`, `material: null`, `color: ""` but a stale `weight`
  (539 g); the service ignores the weight and the UI shows "Untagged". Yankee
  lanes report `status: "None"` while `filament_status` is `Ready`, so the UI
  relies on `filament_status`.
- 2026-10-14 (C1): First CI runs on github.com/bobomb/afc-spool-scan
  (`touch-ui`). Run 1 found three problems the Windows PC could not:
  a timing race in the evdev reconnect test, LVGL 9.6's evdev driver needing
  `libevdev` (pkg-config `libevdev`, now in CI and `install-spoolpi.sh`), and
  `windows-latest` now shipping Visual Studio 2026 with CMake 4.4 (CI uses the
  `windows-vs2026` preset; `windows` stays on VS 2022 for the PC, whose
  Strawberry CMake 3.29 defaults to Ninja without a generator). Run 2 was green:
  pytest on Ubuntu and Windows (the Linux hidraw pipe test runs there), UI
  builds for `pi` (DRM + evdev), `sdl`, `headless` and `windows-vs2026` with
  13/13 CTest each, and the UI end-to-end tests against the simulated service
  on Linux. The headless job uploads the snapshot PNGs as the `ui-snapshots`
  artifact. GCC `-Wall -Wextra` warnings in our code are fixed.
- 2026-10-15 (P1, U9, P5): First install on spoolpi, in a separate clone
  `~/afc-spool-scan-touch` (branch `touch-ui`); the production checkout,
  `usb-qr-scanner.service` and systemd units were not touched. `apt` pulled
  20 new packages and upgraded 10 (libdrm2 and the Python 3.13 point release,
  required by the `-dev` packages). The UI build took ~6 min (LVGL ~540
  objects, 4 cores, peak 68 °C, `throttled=0x0`); disk use ~0.5 GB (3.3 GB
  free after). On arm64: 13/13 CTest and 178/178 pytest (incl. the hidraw
  pipe test and UI end-to-end tests). The UI took DRM master as uid 1000 and
  the panel scanned out its framebuffer; `station-ui` stdout is block
  buffered when not on a terminal, so it is now line buffered for the
  journal.
- 2026-10-15 (P4): Cutover at 10:27 with `scripts/deploy-spoolpi.ps1` (push,
  pull, venv, UI build) and a guarded switch that would have restored
  `usb-qr-scanner.service` if the station was not active or could not open
  the scanner. `config.env` gained `PRINTERS` and `STATION_*` (without
  `PRINTERS` the station falls back to `MOONRAKER_HOSTS` and names the
  printers by IP). `systemctl --user disable` on a linked unit deletes the
  link, so the rollback re-enables `usb-qr-scanner.service` by full path.
  A uinput keyboard on spoolpi confirmed the python-evdev read, grab and keymap
  path on the real kernel; it also showed that writing a whole code without
  yielding overflows the evdev client buffer (~64 events) and drops the
  start, which a real scanner at USB speed does not do. The temporary clone
  `~/afc-spool-scan-touch` was removed after the cutover.
- 2026-10-15 (P4 parity): First real use. The DYMO appeared as
  `/dev/hidraw1` (group `input` via `99-dymo-scale.rules`; `hidraw0` is
  another root-only HID device) and was picked up within seconds of being
  switched on. Scan of spool 46 on the scale: 992.2 g saved, AFC replied
  `Spool ID '89' being overwritten for next load: '46'` on Kilo (the
  pending 89 came from a bash-script scan the night before) and
  `Spool ID set for next load: '46'` on Yankee. The user then loaded spool 46
  into Kilo; AFC consumed the pending ID (`Weight remaining for SpoolID
  46: 852.2` = 992.2 g − 140 g tare), the service cleared its pending, and a
  later Load + Undo on Kilo correctly restored "no pending spool", while
  Load + Undo on Yankee restored 46 — matching AFC's own `gcode_store`.
  No audio or other warnings in the journal.
- 2026-10-15 (reboot): `sudo systemctl reboot` of spoolpi at 10:56. Both
  user services started unattended at 13.8 s after boot (linger), with no
  restarts; both printers connected at 18 s, the scanner was opened and the
  UI took the panel. The DYMO loses power over a reboot and shows "absent"
  until switched on. Journals are volatile (`/run/log/journal`), so
  `journalctl --user -u …` finds no files after a reboot; `--user-unit`
  (used by `tail-logs.sh` and the docs) works for `adm` members. The
  backlight came up at the kernel default 12/255 and the UI only wrote it on
  idle changes, so the panel stayed dim until the first dim/wake; the UI now
  sets the awake level at startup.
- 2026-10-15 (empty spool tare): Decided that Empty spool also sets the
  filament's default `spool_weight` (product plan §7). Spoolman's filament
  PATCH accepts `spool_weight: null` (only density and diameter refuse
  null), so undo can restore an unset default. A failed filament PATCH
  after the spool PATCH reports `spoolman_error` with the spool part kept
  and undoable. The confirm dialog now sizes its message from the wrapped
  text (it had a fixed two-line slot).
- 2026-10-15 (re-layout, U10): Lane tiles need each spool's initial weight
  and colours, which AFC does not publish; `station/catalog.py` caches them
  from Spoolman (10 min TTL, failures retried after 30 s, filled for free by
  every look up/weigh) and fetches missing ones in the background, so the
  printer state never waits on Spoolman and shows `remaining_pct: null` until
  known. LVGL's `lv_obj_set_style_bg_grad` keeps a pointer to the gradient
  descriptor, so each tile owns its `lv_grad_dsc_t`. `LV_LABEL_LONG_MODE_DOTS`
  needs a fixed label height or it wraps ("Untagged" in a 71 px tile).
  `lv_font_conv` output has the generating machine's paths in its header;
  the committed font has them removed, and the placeholder test now also
  rejects user-profile and `/home/<user>` paths.
- 2026-10-15 (history rewrite): The fork-only commits of `touch-ui` and
  `spool-weight` were rewritten with git-filter-repo to remove real host
  names, IPs and the SSH user. Placeholders: station host `spoolpi`,
  printers Kilo and Yankee (chosen so sorted orders and tests are
  unchanged), IPs in 192.0.2.0/24, user `pi`. `master` and the
  upstream base `7b41331` are untouched. The deploy script reads the real
  host and user from git-ignored `deploy.env`. Real printer names still come
  from `config.env` on the Pi, so the panel is unchanged.

- 2026-11-15 (Bambu H3C): Bambuddy 1.3.1 verified read-only with the
  station key: `GET /printers/1/status` gives `state` (FINISH, RUNNING, …),
  `progress` in percent, `subtask_name`, `hms_errors[]` (`severity` 1 error,
  2 warning, 3 note; `description`), `ams[]` with unit `id` 32 and nine
  `tray[]` entries (`exists`, `state` 9 empty / 27 loaded without tag /
  283 RFID, `tray_type`, `tray_color` RRGGBBAA, `tray_uuid`), `tray_now`
  (255 = none, 28 + slot) and per-tool external inputs in `vt_tray`
  (247–255, ignored). The websocket sends one `printer_status` per printer
  right after connect and then only on change; it answers `{"type": "ping"}`
  with `pong`. Bambuddy refuses a websocket without a valid token by closing
  with 4401 before accept.
- 2026-11-15 rollback to the version before the H3C work: on spoolpi
  `cd ~/afc-spool-scan && git fetch origin && git checkout pre-h3c &&
  ./scripts/install-spoolpi.sh --update`, then
  `cp ~/.local/state/spool-station/config.env.pre-h3c config.env` and
  `systemctl --user restart spool-station spool-station-ui`. The fork keeps
  branch `touch-ui-pre-h3c` at the same commit.
- 2026-11-16 (H3C writes on): untagged spools report `remain: -1` (no
  amount on the H3C's screen) even after a Bambuddy assignment, because
  Bambuddy 1.3.1 only sends `ams_filament_setting`, which has no weight.
  The H3C does accept a weight: Bambu Studio's slot dialog sends
  `{"print": {"command": "set_filament_weight", "ams_id", "slot_id",
  "total", "remain", "src_id": 1}}` (grams, 1–10000, remain ≤ total) right
  after `ams_filament_setting` succeeds; the printer then reports `remain`
  in % and counts it down while printing. Setting 965 g of 1000 g on slot
  3H-1 by hand gave `remain: 96`. Bambuddy has no API for it, so the
  station sends it over its own short MQTT connection (§6.7, task B11; the
  printer runs in developer mode), and a Bambuddy issue and PR propose it
  upstream. Bambuddy's weight sync is on but left Spoolman's 966 g
  unchanged.
- 2026-11-29 (Bambuddy dev + PR): after the printer's AMS dropped out and
  came back at 23:19, the H3C refused `set_filament_weight` from Bambuddy
  and the station for about 5 min (`mqtt message verify failed`, HMS
  0500050000010007, shown on the station as the H3C's error) and then took
  them again; the station's retry set the weights. All slots then matched
  Spoolman except 3H-6: #103, Bambu's RFID Support for PLA (500 g spool),
  455 g sent as "455 of 500 g" and accepted, but the H3C reports 45 %, so it
  keeps 1000 g as the total of that RFID spool. Spoolman (455 g) was not
  changed.
- 2026-11-29: spoolpi's Bambuddy moved from 1.3.1 + PR #3586 (b0c0039) to
  `dev` 7feb5fe (1.3.3b1) + PR #3586 f691017: the image
  `bambuddy:1.3.3b1-pr3586-f691017` is `maziggy/bambuddy:daily` (pinned by
  digest; its backend and `requirements.lock` checked identical to
  7feb5fe) with the PR's 10 backend files on top, built from
  `~/bambuddy/dev-pr3586`. Slot assignments and every Spoolman weight were
  unchanged after the switch. Rollback: stop Bambuddy, restore
  `~/bambuddy/backups/bambuddy_data-1.3.1-pr3586-b0c0039-20261129-233613.tgz`
  into the `bambuddy_bambuddy_data` volume (1.3.1 may not read a database
  the dev build has updated), set `image: bambuddy:1.3.1-pr3586-b0c0039` in
  `docker-compose.yml` and `docker compose up -d`.
- 2026-11-30: second review round of #3585/#3586 deployed for testing:
  `bambuddy:1.3.3b1-pr3586-eaa3f43` is the 2026-11-30 `daily` image
  (`sha256:c113d04…`, backend checked identical to `dev` 7439170) with the
  PR's 11 backend files at the local, unpushed eaa3f43, built from
  `~/bambuddy/dev-pr3586/next`. Assignments and Spoolman weights unchanged.
  Previous image `bambuddy:1.3.3b1-pr3586-f691017`, data backup
  `backups/bambuddy_data-1.3.3b1-pr3586-f691017-20261130-160303.tgz`.
