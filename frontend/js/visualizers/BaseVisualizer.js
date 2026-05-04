// BaseVisualizer.js
// -----------------------------------------------------------------------------
// Every visualizer module (sorting / graph / tree / ...) implements this small
// interface. The StepQueue calls `apply(event, {animate})` for each event in
// order. Visualizers own a reference to the SVG element and decide how to map
// payload fields to D3 selections / transitions.
//
// Convention: the very first event for any algorithm is `type === "init"` and
// carries everything the visualizer needs to build the initial scene.
// -----------------------------------------------------------------------------

export class BaseVisualizer {
  constructor(svg, { getSpeed } = {}) {
    this.svg = svg;
    this.getSpeed = getSpeed ?? (() => 1.0);
  }

  // duration() returns animation duration in ms, scaled by current speed.
  duration(base = 250) {
    const s = Math.max(0.05, this.getSpeed());
    return Math.max(20, base / s);
  }

  // Clear the SVG between runs.
  clear() {
    this.svg.selectAll('*').remove();
  }

  // To be implemented by subclasses.
  // eslint-disable-next-line no-unused-vars
  apply(event, { animate } = { animate: true }) {
    throw new Error('apply() not implemented');
  }
}
