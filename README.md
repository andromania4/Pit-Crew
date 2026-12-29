[README.md](https://github.com/user-attachments/files/36962986/README.md)
# Pit Crew — Bengaluru Ride Dispatch Simulator

A modular **C11** ride-dispatch simulator and custom HTTP/JSON server paired with an interactive **Bengaluru OpenStreetMap** dashboard — built with **zero runtime dependencies** (no Node.js, Python, Flask, or external backend frameworks).

> **Live Demo:** [https://pit-crew-yg8i.onrender.com](https://pit-crew-yg8i.onrender.com)

---

## Features

- **16 Bengaluru service zones:** MG Road, Indiranagar, Koramangala, Jayanagar, Majestic, Hebbal, Whitefield, Electronic City, Yelahanka, HSR Layout, Marathahalli, Rajajinagar, Banashankari, Malleshwaram, JP Nagar, and Bellandur.
- **Road-corridor shortest-path dispatch:** Weighted Bengaluru graph (32 road-corridor edges in meters) using **Dijkstra's algorithm** — picks the truly closest available driver by road-network path distance and scales automated ride durations from trip distance (~5 km per tick, bounded `1–10` ticks).
- **Interactive city map:** Click directly on the map or choose from the 16 zones to pin pickup and destination. Snaps clicks via Haversine distance and previews street routes using the public OSRM demo API (with dashed polyline fallback).
- **Manual vs. automated dispatch:**
  - Manual requests dispatch immediately without starting the automated tick loop and log road distance, pickup distance, and hop count to the Activity Log (or queue in FIFO order if all drivers are busy).
  - Automated simulation supports **Start**, **Pause**, single-step **+ Next tick** (without resuming continuous play), **Add driver**, **Undo**, and **Reset**.
- **Quadtree visualizer:** Inspect how drivers are partitioned across the normalized Bengaluru service area.
- **Data exports:** Download Activity Log (CSV/JSON) and driver data (all drivers CSV or individual driver JSON) directly from C engine state.

---

## Data Structures & Algorithms (`src/`)

| Component | Structure / Algorithm | Purpose |
| --- | --- | --- |
| Pending rides | **FIFO Queue** (`RequestQueue`) | Holds waiting ride requests in arrival order (`queue_peek` preserves FIFO when all drivers are busy) |
| Undo history | **LIFO Stack** (`UndoStack`) | Reverts active rides or completed manual rides and restores driver location/status |
| Event log | **LIFO Stack** (`ActivityStack`) | Bounded recent-event stack (`MAX_ACTIVITY_LOGS = 64`) |
| Active rides | **Singly Linked List** (`RideNode`) | Tracks ongoing automated rides and remaining ticks |
| Completed rides | **Doubly Linked List** (`HistoryNode`) | Stores completed ride history and supports removing undone manual rides from any position |
| Spatial index | **Point-Region Quadtree** (`spatial.c`) | Organizes free drivers by normalized Bengaluru coordinates without Euclidean pruning |
| Road network | **Weighted Graph + Dijkstra** (`graph.c`) | 16-zone, 32-edge Bengaluru road-corridor graph (distances in meters) |
| Driver ranking | **Binary Min-Heap** (`Candidate`) | Selects the available driver with the smallest Dijkstra path distance |
| Driver lookup | **Open-Addressed Hash Table** (`driver_hash[257]`) | Maps driver IDs to array indices in O(1) expected time |

---

## Project Structure

```text
├── frontend/
│   ├── index.html          # Dashboard layout & Quadtree modal
│   ├── style.css           # Dark theme styling
│   └── app.js              # Map (Leaflet/OSRM), Haversine snapping, API client, exports
├── src/
│   ├── pitcrew.h           # Core structs & simulation API
│   ├── graph.h / graph.c   # Bengaluru road-corridor graph & Dijkstra
│   ├── spatial.h / .c      # Point-Region Quadtree spatial index
│   ├── structures.h / .c   # Queue, UndoStack, ActivityStack, linked lists
│   ├── simulation.c        # Dispatch logic, min-heap, hash table, tick engine
│   ├── web_api.c           # Cross-platform C HTTP/JSON server (Winsock + POSIX)
│   └── engine_main.c       # Optional stdin/stdout CLI harness
├── Build-Engine.bat        # Windows MinGW build script
├── Run-Pit-Crew.bat        # Windows launcher (starts server + opens browser)
├── Stop-Pit-Crew.bat       # Windows stop script
└── THIRD_PARTY_NOTICES.txt # OpenStreetMap, Leaflet & OSRM notices
```

---

## Run Locally

### Windows (MinGW GCC)
1. Double-click `Build-Engine.bat` (creates `engine\PitCrewEngine.exe`).
2. Double-click `Run-Pit-Crew.bat` and open `http://127.0.0.1:8765/`.
3. Double-click `Stop-Pit-Crew.bat` when finished.

### Linux / macOS (GCC)
```bash
gcc -std=c11 -O2 -Wall -Wextra -Wpedantic \
    src/web_api.c src/simulation.c src/structures.c src/graph.c src/spatial.c \
    -o PitCrewEngine
./PitCrewEngine
```
Open `http://127.0.0.1:8765/` (or set `PORT=<port>` to override).

---

## HTTP API

| Method | Endpoint | Description |
| --- | --- | --- |
| `GET` | `/api/state` | Current stats, drivers, active rides, recent history, and activity logs |
| `POST` | `/api/command` | JSON command: `{"action": "start" \| "pause" \| "tick" \| "add" \| "undo" \| "reset" \| "request"}` (`request` requires `pickup` and `drop` zone IDs `0–15`) |
| `GET` | `/healthz` | Lightweight health check returning `{"status":"ok"}` |

---

## Limitations & Notes

- **Offline road estimates:** The C backend uses static, realistic Bengaluru road-corridor distances in meters (undirected, without live traffic or one-way restrictions).
- **Shared in-memory state:** All visitors on the live link share the same simulation state; resetting affects everyone currently viewing the page. The free host may sleep after inactivity and reset state back to `TICK 0` on restart.
- **Public map/route services:** Map tiles come from OpenStreetMap and route previews from the public OSRM demo server (subject to availability and rate limits).
- **Synthetic data only:** All driver IDs (`D100`, `D101`, ...) and rides are simulated in memory; zone coordinates represent public Bengaluru neighborhood centers.

---

## Attribution

- Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) (ODbL)
- Mapping UI powered by [Leaflet](https://leafletjs.com/) (BSD 2-Clause)
- Street-route previews via the public [OSRM demo server](https://router.project-osrm.org/)
