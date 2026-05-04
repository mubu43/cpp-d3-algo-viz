# Architecture deep dive

A companion to the top-level [README](../README.md). This file goes one layer
deeper than the README, focused on the *interactions* between modules. If you
just want to run the thing, the README is enough; if you want to extend or
fork it, read this first.

## The three-layer stack

```
┌──────────────────────────────────────────────────────────────────────────┐
│                            FRONTEND (browser)                            │
│  ┌──────────────┐    ┌──────────────┐    ┌────────────────────────────┐  │
│  │ ControlPanel │──▶ │  WsClient    │──▶ │ WebSocket → server         │  │
│  └──────────────┘    └──────────────┘    └────────────────────────────┘  │
│                              ▼                                           │
│                       ┌──────────────┐                                   │
│                       │  StepQueue   │ ◀── rAF drain                     │
│                       └──────┬───────┘                                   │
│                              ▼                                           │
│                       ┌──────────────┐                                   │
│                       │ Visualizer   │ ── D3 transitions on SVG          │
│                       └──────────────┘                                   │
└──────────────────────────────────────────────────────────────────────────┘
                                  │  JSON frames over WS
┌──────────────────────────────────────────────────────────────────────────┐
│                            SERVER (C++ / Crow)                           │
│  /ws onmessage (Crow io_context thread)                                  │
│       │ parse JSON, dispatch                                             │
│       ▼                                                                  │
│  ┌──────────────┐                                                        │
│  │   Session    │ owns: ControlSignal, std::thread, IAlgorithm           │
│  └──────┬───────┘                                                        │
│         │ start() spawns worker                                          │
│         ▼                                                                │
│  ┌──────────────────────────────────────────────────────────────────┐    │
│  │                      ALGORITHM CORE                              │    │
│  │  IAlgorithm (pure virtual)   ◀── BubbleSort / BFS / BSTInsert    │    │
│  │  StepEvent struct                                                │    │
│  │  ControlSignal (pause/step/cancel/speed)                         │    │
│  │                                                                  │    │
│  │  ⚠ NO networking, NO threads of its own, NO I/O, NO globals      │    │
│  └──────────────────────────────────────────────────────────────────┘    │
└──────────────────────────────────────────────────────────────────────────┘
```

## Threading model

There are exactly two kinds of threads in the C++ process:

1. **Crow I/O threads** (one or more, managed by Asio). They handle the
   WebSocket and HTTP routes and run the message-dispatch lambdas.
2. **One worker thread per `Session`**, spawned in `Session::start`. This
   thread runs `algorithm->run(emit, control)` to completion (or
   cancellation) and then exits.

The `emit` lambda is invoked **on the worker thread**. It calls
`connection.send_text(json)`. Crow's `send_text` is documented as safe to
call from any thread (it posts onto the `io_context`).

Conversely, control commands arrive on Crow I/O threads. They mutate the
`ControlSignal` (atomics + a mutex+cv pair) and notify the worker. So:

| Action                | Reads/writes...               | Thread       |
| --------------------- | ----------------------------- | ------------ |
| algorithm computes    | algorithm-local state         | worker       |
| `emit(ev)` → send     | Crow socket buffers           | worker → I/O |
| `pause`/`resume`/etc. | `ControlSignal`               | I/O          |
| `wait_if_paused()`    | `ControlSignal`               | worker       |
| connection close      | Sessions map, then `~Session` | I/O          |

The `~Session` destructor cancels and joins. Joining on the I/O thread is
acceptable here because the worker is guaranteed to exit promptly once
cancelled (it checks the flag at every step). A more paranoid design would
move the join off the I/O thread.

## Lifetimes and ownership

- **`AlgorithmRegistry`** is a Meyers singleton; lifetime = process.
- **`Session`** is owned by a `std::shared_ptr` in the connection map keyed
  by the `crow::websocket::connection*`. It outlives the connection only
  briefly during teardown.
- **`IAlgorithm`** is owned by `Session`'s worker thread (moved into the
  thread's lambda). It dies when the thread function returns.
- **`ControlSignal`** is owned by `Session` and lives until `stop()` clears
  it. The worker holds a raw reference; `stop()` joins the thread before
  destroying the signal, so the reference is always valid for the duration
  of the worker.

## Why a queue on the frontend, even though we pace on the backend?

Three reasons:

1. **Network is bursty.** TCP can deliver several events in one read.
2. **Browsers can't transition faster than the display refresh.** Forcing
   each `apply()` into a single requestAnimationFrame tick keeps the GPU
   happy.
3. **Speed control belongs to the frontend.** "Slower" means "fewer events
   per frame", which is trivially expressed as a queue drain budget. Trying
   to make this a server-side concern (e.g. drip-feed) couples the
   algorithm's pace to the renderer's pace, which is exactly what we want
   to avoid.

## Failure modes and what protects us

| Failure                              | Where it would manifest      | Protection                                 |
| ------------------------------------ | ---------------------------- | ------------------------------------------ |
| Client disconnects mid-run           | worker still emitting        | `Session::stop` cancels + joins on close   |
| Server bug throws inside `run`       | worker thread aborts         | `try/catch` in worker lambda → error frame |
| Client sends garbage JSON            | `nlohmann::json::parse`      | `try/catch` → `{"type":"error"}`           |
| Algorithm spams events too fast      | client OOMs                  | server pacing + client high-water fast-fwd |
| User slams speed slider to 5x        | jank / dropped frames        | per-frame budget + fast-forward            |
| Path traversal via `/<path>`         | reading `/etc/passwd`        | `weakly_canonical` + prefix check          |

## What this design does **not** address

- Multi-user collaborative sessions (would need a shared `Session` and an
  authoritative ordering layer).
- Server-side replay/scrubbing — we'd need to record the event stream
  somewhere addressable.
- Algorithms that need *input* mid-run (e.g. "click to insert this value").
  The current command set is one-way; adding a `cmd: "input"` is
  straightforward but hasn't been done.
