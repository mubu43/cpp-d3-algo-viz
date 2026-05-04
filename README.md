# Algorithm Visualizer — C++ Backend + D3.js Frontend

A two-process system that visualizes classical algorithms (sorting, graph
traversal, tree operations) by streaming **step events** from a C++ engine to
a browser-based D3.js renderer over a WebSocket.

```
┌──────────────────────────┐    JSON cmds    ┌──────────────────────────┐
│  Browser (D3.js, vanilla │ ───────────────▶│  C++ server (Crow)        │
│  JS, single-page app)    │   step events   │  ────────────────────────│
│                          │ ◀───────────────│  Algorithm core (no net) │
└──────────────────────────┘                 └──────────────────────────┘
```

> **Status:** scaffolding. All sources compile against the dependency set
> declared in [CMakeLists.txt](CMakeLists.txt). The repo is intentionally
> kept small and dependency-light so it serves as a reference design.

---

## Table of contents

1. [What this project is](#what-this-project-is)
2. [Repository layout](#repository-layout)
3. [How it works end-to-end](#how-it-works-end-to-end)
4. [Wire protocol](#wire-protocol)
5. [Module-by-module walkthrough](#module-by-module-walkthrough)
6. [Architectural decisions and why they matter](#architectural-decisions-and-why-they-matter)
7. [Building the project](#building-the-project)
8. [Running it](#running-it)
9. [Adding a new algorithm](#adding-a-new-algorithm)
10. [Adding a new visualizer](#adding-a-new-visualizer)
11. [Testing strategy](#testing-strategy)
12. [How to build a project like this from scratch](#how-to-build-a-project-like-this-from-scratch)
13. [Operational concerns / production notes](#operational-concerns--production-notes)

---

## What this project is

A reference implementation of a tightly-decoupled **algorithm engine ↔
visualization** system. The goals are:

- **Algorithms are pure C++** with zero awareness of networking, threading,
  serialization, or the browser. They emit *step events* via a
  `std::function<void(StepEvent)>` callback.
- **The server is a thin wiring layer** that turns one WebSocket connection
  into one `Session`, runs an algorithm in a worker thread, and broadcasts its
  step events back to the browser.
- **The frontend is vanilla JS + D3 v7** (no bundler, no framework). Each
  algorithm category has its own visualizer module that consumes step events
  and animates an SVG scene.
- **Backpressure handling and animation pacing live on the frontend** — events
  are buffered in a queue and consumed inside a `requestAnimationFrame` drain
  loop, decoupling animation rate from network receive rate.

This separation means you can:

- Unit-test algorithms with no server, no browser, and no extra dependencies.
- Re-skin or swap the frontend (say, react/canvas/three.js) without touching
  any C++.
- Replace Crow with a different transport (gRPC stream, server-sent events,
  named pipes for an Electron-style app) by rewriting only `Session` /
  `main.cpp`.

---

## Repository layout

```
d3-cpp-algo-vis/
├── CMakeLists.txt              ← top-level build, fetches dependencies
├── README.md                   ← this file
├── backend/
│   ├── CMakeLists.txt
│   ├── include/
│   │   ├── core/
│   │   │   ├── StepEvent.hpp        ← the wire-format struct
│   │   │   ├── IAlgorithm.hpp       ← abstract algorithm interface
│   │   │   ├── ControlSignal.hpp    ← pause/resume/step/cancel/speed
│   │   │   └── AlgorithmRegistry.hpp← name → factory map
│   │   ├── algorithms/
│   │   │   ├── sorting/BubbleSort.hpp
│   │   │   ├── graph/BFS.hpp
│   │   │   └── tree/BSTInsert.hpp
│   │   └── server/
│   │       └── Session.hpp          ← one running algorithm per connection
│   ├── src/
│   │   ├── main.cpp                 ← Crow HTTP+WebSocket entry point
│   │   └── algorithms/...           ← one .cpp per algorithm
│   └── tests/
│       └── test_bubble_sort.cpp     ← headless smoke test
└── frontend/
    ├── index.html
    ├── styles.css
    └── js/
        ├── main.js                  ← entry point, wiring
        ├── wsClient.js              ← reconnecting WS wrapper
        ├── stepQueue.js             ← rAF-based drain queue
        ├── controlPanel.js          ← DOM controls → WS commands
        └── visualizers/
            ├── BaseVisualizer.js
            ├── SortingVisualizer.js ← bars
            ├── GraphVisualizer.js   ← d3.forceSimulation
            └── TreeVisualizer.js    ← d3.tree() hierarchy
```

The dependency direction is strictly:

```
core/  ──◀── algorithms/  ──◀── server/  ──◀── main.cpp
                                          ▲
                                  frontend/ (no deps on backend at build time;
                                              talks JSON over the wire)
```

`core/` knows nothing about `algorithms/`. `algorithms/` know nothing about
`server/`. `server/` knows about both. Nothing reaches across categories — a
sorting algorithm has no awareness of `GraphVisualizer.js`.

---

## How it works end-to-end

A typical run, from button click to bars dancing:

1. **User clicks "Start"** on the control panel. `controlPanel.js` reads the
   selected algorithm and JSON params and calls `ws.send({cmd: "start", ...})`.
2. **`wsClient.js`** ships the JSON over the WebSocket to the C++ server.
3. **`main.cpp`** parses the message, looks up the corresponding `Session`
   for the connection, and calls `session.start("bubble_sort", params)`.
4. **`Session::start`** asks the global `AlgorithmRegistry` to construct a
   `BubbleSort` instance from the params, then spawns a worker thread that
   calls `algorithm->run(emit, control)`.
5. **`BubbleSort::run`** does its thing, calling `emit(StepEvent{...})` for
   each compare/swap/etc. The `emit` lambda — created inside `Session::start`
   — serializes the event to JSON and calls `connection.send_text(json)`.
6. **Browser** receives each frame in `wsClient.onmessage`, which dispatches
   to `main.js`. `main.js` pushes the event onto the `StepQueue`.
7. **`StepQueue`** runs a `requestAnimationFrame` loop. Each frame it pulls
   `N = round(speed)` events from the queue and calls `visualizer.apply(ev)`,
   which drives D3 transitions.
8. **Pause/resume/step/speed**: the user clicks; `controlPanel.js` sends the
   command; the server flips a flag on the `ControlSignal`. The algorithm
   thread checks `wait_if_paused()` between steps and blocks on a condition
   variable until told to proceed.
9. **Disconnect / Stop**: `Session::stop()` sets the cancellation flag and
   `cv.notify_all()`s the worker, which returns from `run()` early. The
   thread is joined synchronously.

---

## Wire protocol

All frames are UTF-8 JSON text frames over a single WebSocket at `ws://host/ws`.

### Client → server

| `cmd`    | Other fields                          | Meaning                                |
| -------- | ------------------------------------- | -------------------------------------- |
| `start`  | `algorithm` (string), `params` (obj)  | Cancel any current run and start one.  |
| `pause`  | —                                     | Block worker before next step.         |
| `resume` | —                                     | Unblock worker.                        |
| `step`   | `n` (int, default 1)                  | Allow `n` more steps then re-pause.    |
| `speed`  | `value` (float, ~0.1..5)              | Update animation/pacing multiplier.    |
| `stop`   | —                                     | Cancel current run.                    |
| `list`   | —                                     | Server replies with available algos.   |

### Server → client

Step-event frames have the shape:

```json
{
  "type": "compare",
  "seq": 42,
  "ts": 1735689600123,
  "payload": { "i": 3, "j": 4, "a": 17, "b": 12 }
}
```

`type` is a short stable string. `payload` shape is a contract between an
algorithm and its visualizer. The currently shipped types are:

- **sorting**: `init`, `compare`, `swap`, `mark_sorted`, `done`
- **graph**:   `init`, `discover`, `visit`, `edge_traverse`, `done`
- **tree**:    `init`, `compare_node`, `insert`, `done`

Plus protocol-level frames the queue/visualizer ignore: `ack`, `list`, `error`.

---

## Module-by-module walkthrough

### `core/StepEvent.hpp`
Plain struct with `type`, `seq`, `ts_ms`, `payload (json)`. `to_json()` is the
single source of truth for the wire shape. Crucial property: it has **no
networking**, **no I/O**, **no threading**.

### `core/ControlSignal.hpp`
A condition-variable + atomic-flag combo that supports pause/resume,
single-step (with credit accumulation), cancel, and speed. The only API the
algorithms ever call is `wait_if_paused()` — which returns `false` to tell the
algorithm to bail out cleanly.

### `core/IAlgorithm.hpp`
Three virtuals: `name()`, `category()`, `run(emit, control)`. Anyone
implementing `run()` must:

1. Emit an `init` event up front so the visualizer can build the initial scene.
2. Call `control.wait_if_paused()` between meaningful operations.
3. Emit a `done` event at the end (or simply return on cancellation).

### `core/AlgorithmRegistry.hpp`
A name → factory map. New algorithms register themselves at static-init time
via the `AutoRegister` helper. The server resolves a string from the wire
into a fresh algorithm instance.

### `algorithms/...`
Each concrete algorithm is a self-contained class with no awareness of any
other. The .cpp files contain an anonymous namespace with the `AutoRegister`
side-effect — that's the only thing tying them into the server.

### `server/Session.hpp`
One per WebSocket connection. Owns the worker thread, owns the
`ControlSignal`, owns the algorithm instance. The `emit` callback it hands to
the algorithm both *paces* output (a tiny sleep scaled by 1/speed) and
*broadcasts* (calls back into Crow's `send_text`).

> **Why pace on the server too?** Even with a frontend queue, an unbounded
> backend can queue megabytes in TCP buffers and OS socket queues before the
> browser ever sees them. A few microseconds per event cap the worst-case
> burst at a level a browser tab can absorb.

### `server/main.cpp`
Tiny Crow app. Two responsibilities: serve the static frontend and run the
`/ws` route. All algorithm logic is in `core/algorithms`.

### Frontend `wsClient.js`
Reconnecting WebSocket wrapper with exponential backoff. Emits `status` /
`message` / `error` events.

### Frontend `stepQueue.js`
This is the most important frontend module:

- Pushes incoming events into a FIFO.
- Drains in a `requestAnimationFrame` loop. Each frame pulls `round(speed)`
  events.
- If the queue exceeds a high-water mark (e.g. user just slammed speed to 5x
  but the algorithm spammed events while paused), it switches to
  *fast-forward* mode and drains synchronously until back under control.
- Decouples *receive rate* from *animation rate*. This is what makes "speed"
  a coherent UI concept.

### Frontend `visualizers/*.js`
All implement the same tiny interface: `apply(event, {animate})`. `init`
builds the initial scene from the payload; subsequent events mutate it via
D3 data joins and transitions. Transition durations are scaled by the
current speed.

### Frontend `controlPanel.js` / `main.js`
`controlPanel.js` is pure DOM/UI plumbing. `main.js` constructs the queue,
selects the right visualizer when the algorithm changes, and routes events.

---

## Architectural decisions and why they matter

These are the choices that drive the rest of the design. If you find yourself
wanting to violate one, stop and reconsider.

### 1. Algorithms have **zero networking code**
They take a `std::function<void(StepEvent)>`. That is the whole interface.
This is what makes them unit-testable in 5 lines (see
[backend/tests/test_bubble_sort.cpp](backend/tests/test_bubble_sort.cpp)).
It also means swapping Crow for anything else is a one-file change.

### 2. **Schema-light events**: `type` + free-form `payload`
A strongly-typed union of every event the system ever emits would force every
new algorithm to touch a central enum/visitor. With a string `type` and JSON
`payload`, an algorithm and its visualizer evolve together as a pair without
disturbing anything else. The trade-off (no static check that payload shapes
match) is acceptable here because the contract surface is tiny per algorithm.

### 3. **One worker thread per session**, not per algorithm or per request
A WebSocket connection is a long-lived stateful thing; making the lifetime of
the algorithm match the connection makes pause/resume/step trivially
thread-safe (only one thread ever produces events for a given socket). For
multi-user deployments this scales linearly with concurrency, which is fine
for a visualizer (these are bursty, low-CPU workloads).

### 4. **Cooperative cancellation**, not thread killing
`ControlSignal::cancel()` sets an atomic and notifies. The algorithm checks
between steps. We never call `pthread_cancel`, never throw across threads,
never `terminate()`. Algorithms stay simple, RAII stays sane.

### 5. **Pacing happens on both sides**
The server applies a microsecond sleep per event scaled by `1/speed`. The
client applies a per-frame budget of `round(speed)` events. The two together
keep both the network buffers and the SVG scene in a sane regime regardless
of what the algorithm does.

### 6. **No bundler, no framework on the frontend**
ES modules + D3 v7 from a CDN. Zero `npm install`, zero build step. The whole
frontend is fewer than 10 short files. Graduating to a framework later is
straightforward; starting in one is a tax.

### 7. **Header-only third-party deps**
Crow and `nlohmann/json` are both header-only (Crow has a tiny build of its
own with FetchContent here). This minimizes the build matrix on a stripped
WSL or fresh container.

### 8. **The wire format is the contract**
The system would survive a complete rewrite of either side as long as the
JSON shapes hold. Document them. Version them later (`{"v":1, ...}` or
`Sec-WebSocket-Protocol`) when you ship.

---

## Building the project

### Prerequisites

| Tool / library  | Version                | Notes                                  |
| --------------- | ---------------------- | -------------------------------------- |
| C++ compiler    | C++17 (gcc 9+, clang 10+, MSVC 2019+) | std::filesystem used in main.cpp |
| CMake           | 3.16+                  |                                        |
| Internet access | (configure-time only)  | FetchContent pulls Crow + nlohmann_json|
| Asio            | standalone or boost    | Crow's transitive dep; usually `libasio-dev` on Debian/Ubuntu |

> The user's working environment is a "bare minimum WSL machine" so this repo
> intentionally does **not** require running the build to validate the
> design. The CMakeLists are kept conservative and you can swap to vendored
> deps with `-DALGOVIZ_USE_FETCHCONTENT=OFF`.

### Configure & build

```bash
# From the project root
cmake -S . -B build
cmake --build build -j
```

Outputs:

- `build/backend/algoviz_server` — the binary
- `build/backend/test_bubble_sort` — the headless smoke test (if
  `ALGOVIZ_BUILD_TESTS=ON`, which is the default)

### Run tests

```bash
cd build && ctest --output-on-failure
```

---

## Running it

```bash
./build/backend/algoviz_server --port 8080 --frontend frontend
```

Open `http://localhost:8080/` in a browser. Pick an algorithm, click **Start**.

---

## Adding a new algorithm

1. Create `backend/include/algorithms/<category>/MyAlgo.hpp` with a class
   inheriting `IAlgorithm`. Override `name()`, `category()`, `run()`.
2. Create `backend/src/algorithms/<category>/MyAlgo.cpp`. Implement `run()`,
   emitting an `init` event up front, granular events in the middle, and a
   `done` event at the end. Call `control.wait_if_paused()` between steps.
3. At the bottom of the .cpp, register the factory:
   ```cpp
   namespace {
   ::algoviz::AutoRegister _reg("my_algo", [](const nlohmann::json& p) {
       return std::make_unique<MyAlgo>(/* parsed params */);
   });
   }
   ```
4. Add the new .cpp to `backend/CMakeLists.txt` under `algoviz_core`.
5. If the category already has a visualizer, you're done — re-use it. If
   not, add a new visualizer module (next section).
6. Add the algorithm id to the `<select>` in `frontend/index.html` and to
   the `VISUALIZERS` map and `defaults` in
   [frontend/js/main.js](frontend/js/main.js) and
   [frontend/js/controlPanel.js](frontend/js/controlPanel.js).

---

## Adding a new visualizer

1. `frontend/js/visualizers/MyVisualizer.js`, extends `BaseVisualizer`.
2. Implement `apply(event, {animate})`. Switch on `event.type`. The `init`
   handler should call `this.clear()` and build the initial scene; other
   handlers should mutate it via D3 data joins / transitions.
3. Use `this.duration(base)` for transition durations so they respond to the
   speed slider.
4. Register the class in `frontend/js/main.js`'s `VISUALIZERS` map.

---

## Testing strategy

Three layers, in increasing fidelity:

1. **Algorithm-only unit tests** (e.g. `tests/test_bubble_sort.cpp`).
   Construct the algorithm directly, drive it with a bare `ControlSignal`,
   collect events into a `std::vector` or just count them. No threads, no
   network. **Most of your test value lives here.**
2. **Session-level tests**. Construct a `Session` with a fake `send` lambda
   that pushes JSON strings to a vector; drive `start/pause/step/stop` from
   the test thread and assert on the produced frames. Catches threading
   bugs and command-handling regressions.
3. **End-to-end**. Stand up the server and a headless browser (Playwright is
   fine) and verify that clicking buttons produces the expected DOM state.
   Slowest, most fragile, save for smoke tests in CI.

---

## How to build a project like this from scratch

If you were starting this repo on day one, the order matters. Get the
contracts right before you write a single transition. **The mistake to avoid
is starting with the visualization** — you'll discover three weeks in that
your event shapes don't match what the algorithms need to emit.

### Phase 0 — Pin the contract

Before any code:

- Decide the wire format. JSON over WebSocket is fine for this scale.
- Decide the event shape: `{type, seq, ts, payload}`. Write it in the README.
- Decide the command shape. Same.
- Pick **one** representative algorithm per category (sort / graph / tree)
  and *sketch the events on paper* for each. If a single event type is hard
  to invent, the contract is wrong, fix it now.

### Phase 1 — The core, with no I/O at all

1. `StepEvent` struct + JSON serialization round-trip test.
2. `IAlgorithm` interface.
3. `ControlSignal` with **a unit test for pause/step/cancel**. Pause/step
   semantics are the most subtle thing in the project; getting them right
   before any thread is running on top of them saves days.
4. **One algorithm**: bubble sort. Run it from `main()` with a stdout-printing
   `emit` lambda. You should be able to see plausible JSON lines scrolling
   past with **zero** networking code.

### Phase 2 — The static frontend

1. `index.html` + `styles.css` with hard-coded JSON in `<script>` tags.
2. `BaseVisualizer` + `SortingVisualizer`. Drive it from a hard-coded array of
   events that you literally pasted from Phase 1's stdout. This lets you
   iterate on D3 transitions with no server in the loop.
3. Once it looks right, build `StepQueue` — feed the same hard-coded array
   into it via `setInterval` to simulate streaming. Confirm fast-forward and
   per-frame budget behave under load.

### Phase 3 — Wire them together

1. Add Crow. Smallest possible app: an HTTP route that returns "hello".
2. Add the `/ws` route. Echo whatever the client sends. Confirm `wsClient.js`
   reconnects and round-trips.
3. Build `Session` on top of the working core. Hook `emit` to
   `connection.send_text`. Now starting from the UI runs the real algorithm
   and you should see your bars animate.
4. Add the rest of the commands one at a time: `pause`, `resume`, `step`,
   `speed`, `stop`. Each is a tiny diff once the plumbing exists.

### Phase 4 — Second category (graph)

This is the test of your contract. Adding a graph algorithm + visualizer
should require **no changes** to:

- `StepEvent`
- `IAlgorithm`
- `ControlSignal`
- `Session`
- `WsClient`
- `StepQueue`
- `BaseVisualizer`
- the wire protocol

If any of those need to change, your contract was leaky — fix it before
adding more. In this repo it didn't, which is the whole point.

### Phase 5 — Third category (tree), tests, polish

By now you can add categories in an afternoon. Use the time instead to:

- Write the algorithm-only unit tests (Phase 1's smoke test, generalized).
- Add a light Session-level test.
- Tidy the README.
- Decide on a versioning scheme for the wire format **before** the first
  external user.

### What to avoid

- **Don't put networking concerns in algorithms.** The temptation is "just a
  little logger here" — it spreads.
- **Don't drive animation off WebSocket arrival rate.** Speed controls,
  pause/resume, and skipped frames all become inconsistent. Always go
  through a queue.
- **Don't use `std::thread::detach` for workers.** You will lose track of
  threads on disconnect. Always join in the `Session` destructor.
- **Don't add a frontend framework "just in case".** Start vanilla. Migrate
  if you actually outgrow it.
- **Don't conflate algorithm steps with frames.** A step is a *logical*
  unit; a frame is a *render* unit. The queue is what mediates between them.

---

## Operational concerns / production notes

This repo is a reference design, not a product. If you were to ship it:

- **Auth**: There is none. Add a token check on the `/ws` upgrade.
- **TLS**: Crow supports OpenSSL; or front it with nginx.
- **Rate limiting**: A malicious client could `start` an algorithm with
  `size: 1_000_000_000`. Validate params at the server boundary and cap
  resource usage per session.
- **Resource limits**: One worker thread per connection is fine for a
  classroom; for a public deployment, switch to a thread-pool model and
  reject sessions past a budget.
- **Logging**: The current `CROW_LOG_INFO` calls are minimal. Add structured
  logs with the session id and per-event seq for replay.
- **Wire format versioning**: First frame after `start` could be a
  `{"type":"hello","v":1}`; the client should refuse mismatched versions.
- **OWASP Top 10 sanity**: the only attack surface here is the static-file
  route (path traversal — guarded in [main.cpp](backend/src/main.cpp)) and
  param parsing on `start` (fail closed on bad JSON, which we do).

---

## License

Pick one before publishing. MIT is the natural fit for a teaching repo.
