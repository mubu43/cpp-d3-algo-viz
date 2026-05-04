// stepQueue.js
// -----------------------------------------------------------------------------
// Decouples WebSocket receive rate from animation rate.
//
// Why this exists:
//   * The C++ backend can fire StepEvents far faster than D3 transitions can
//     run. If we tried to render each one as it arrives we'd starve the
//     browser, miss frames, or visibly fall behind.
//   * If we instead let arrival rate drive animation rate, "speed=2x" becomes
//     incoherent (the wire rate is set by the algorithm, not by us).
//
// Strategy:
//   * Push every incoming event into a FIFO queue.
//   * Drain the queue from a requestAnimationFrame loop. Each frame, consume
//     events until either the per-frame budget (events/frame) is reached or
//     the visualizer says "I'm mid-transition, give me the next frame".
//   * If the queue grows past a high-water mark (e.g. user scrubbed speed
//     way up), batch-collapse: ask the visualizer to fast-forward by applying
//     events without animation.
// -----------------------------------------------------------------------------

export class StepQueue {
  constructor({ visualizer, getSpeed, highWater = 200 } = {}) {
    this.q = [];
    this.visualizer = visualizer;
    this.getSpeed = getSpeed ?? (() => 1.0);
    this.highWater = highWater;
    this._running = false;
    this._lastSeq = 0;
    this._raf = null;
  }

  setVisualizer(v) { this.visualizer = v; }

  push(ev) {
    this.q.push(ev);
    if (ev.seq) this._lastSeq = ev.seq;
    if (!this._running) this.start();
  }

  reset() {
    this.q.length = 0;
    this._lastSeq = 0;
  }

  size()    { return this.q.length; }
  lastSeq() { return this._lastSeq; }

  start() {
    if (this._running) return;
    this._running = true;
    const tick = () => {
      this._drain();
      if (this.q.length > 0) {
        this._raf = requestAnimationFrame(tick);
      } else {
        this._running = false;
      }
    };
    this._raf = requestAnimationFrame(tick);
  }

  _drain() {
    if (!this.visualizer) return;

    // If we are way behind, fast-forward by applying events synchronously
    // without animation until we are back under the high-water mark.
    if (this.q.length > this.highWater) {
      while (this.q.length > this.highWater / 2) {
        const ev = this.q.shift();
        this.visualizer.apply(ev, { animate: false });
      }
    }

    // Per-frame budget scales with speed.
    const budget = Math.max(1, Math.round(this.getSpeed()));
    for (let i = 0; i < budget && this.q.length > 0; ++i) {
      const ev = this.q.shift();
      this.visualizer.apply(ev, { animate: true });
    }
  }
}
