PIT CREW — BENGALURU RIDE DISPATCH SIMULATOR
============================================

NO NEW BUILD TOOLCHAIN
---------------------
This version uses the MinGW GCC you already have. It does NOT require:
- Node.js
- npm
- Electron
- Emscripten
- Python
- A separately installed web-server package

BUILD
-----
1. Extract this ZIP into a new folder.
2. Double-click Build-Engine.bat.
3. It compiles the modular C source using MinGW GCC and creates
   engine\PitCrewEngine.exe.

RUN
---
1. Double-click Run-Pit-Crew.bat.
2. Your browser opens http://127.0.0.1:8765/.
3. Keep the minimized "Pit Crew C Bridge" window running while using the app.
4. Double-click Stop-Pit-Crew.bat to stop the bridge when finished.

FEATURES
--------
- 16 Bengaluru service zones (MG Road, Indiranagar, Koramangala, Jayanagar,
  Majestic, Hebbal, Whitefield, Electronic City, Yelahanka, HSR Layout,
  Marathahalli, Rajajinagar, Banashankari, Malleshwaram, JP Nagar, Bellandur).
- Real Bengaluru OpenStreetMap basemap with point-and-click pickup/drop pins.
- Manual ride requests execute immediately without starting the automated tick
  simulation: the driver moves to the destination, the ride is added to history,
  and the event is pushed to the C Activity Log stack.
- Automated tick simulation (Start / Pause / + Next tick) remains separate.
- Activity Log backed by a C LIFO stack (ActivityStack) displaying recent events
  with timestamps, action tags, and data-structure references.
- Download Activity Log (CSV/JSON) and Download Driver Data (all drivers or an
  individual driver CSV/JSON) straight from the C engine state.
- Data structures: FIFO RequestQueue, LIFO UndoStack, LIFO ActivityStack,
  singly linked Active Rides list, doubly linked History list, Point-Region
  Quadtree, weighted Graph + Dijkstra, Candidate Min-Heap, Driver Hash Table.
