// SortingVisualizer.js
// -----------------------------------------------------------------------------
// Renders a horizontal-bar view of the array and animates compare/swap events.
// Uses D3's data-join with a stable key (the original index) and transitions
// the `x` and `height` attributes so swaps are visually clear.
// -----------------------------------------------------------------------------
import { BaseVisualizer } from './BaseVisualizer.js';

export class SortingVisualizer extends BaseVisualizer {
  constructor(svg, opts) {
    super(svg, opts);
    this.array = [];
    this.sortedIdx = new Set();
  }

  apply(ev, { animate } = { animate: true }) {
    const d = ev.payload || {};
    switch (ev.type) {
      case 'init':       return this._init(d);
      case 'compare':    return this._highlight([d.i, d.j], 'compare', animate);
      case 'swap':       return this._swap(d, animate);
      case 'mark_sorted':return this._markSorted(d.index);
      case 'done':       return this._finalize(d);
      default: return;
    }
  }

  _init(d) {
    this.clear();
    this.array = (d.array || []).slice();
    this.sortedIdx.clear();

    const w = +this.svg.attr('width');
    const h = +this.svg.attr('height');
    const n = this.array.length;
    const max = Math.max(...this.array, 1);
    this.bw = w / n;
    this.h = h;
    this.max = max;

    const g = this.svg.append('g').attr('class', 'bars');
    g.selectAll('rect')
      .data(this.array.map((v, i) => ({ v, i })), (d) => d.i)
      .enter().append('rect')
        .attr('class', 'bar')
        .attr('x', (d) => d.i * this.bw)
        .attr('y', (d) => h - (d.v / max) * (h - 10))
        .attr('width', this.bw - 1)
        .attr('height', (d) => (d.v / max) * (h - 10));
  }

  _bar(i) {
    return this.svg.select('g.bars').selectAll('rect')
      .filter((d) => d.i === i);
  }

  _highlight(indices, cls, animate) {
    // Reset compare/swap classes first; keep "sorted" sticky.
    this.svg.selectAll('rect.bar')
      .each(function (d, _i, _nodes) {
        const el = d3.select(this);
        el.classed('compare', false).classed('swap', false);
      });
    indices.forEach((i) => this._bar(i).classed(cls, true));
    if (!animate) return;
  }

  _swap(d, animate) {
    const { i, j, array } = d;
    if (Array.isArray(array)) this.array = array.slice();

    // Update underlying datum so future swaps stay consistent.
    this.svg.select('g.bars').selectAll('rect')
      .each((datum) => {
        if (datum.i === i || datum.j === j) {
          datum.v = this.array[datum.i];
        }
      });

    const sel = this.svg.select('g.bars').selectAll('rect');
    const t = animate ? sel.transition().duration(this.duration(220)) : sel;
    t.attr('y', (datum) => this.h - (this.array[datum.i] / this.max) * (this.h - 10))
     .attr('height', (datum) => (this.array[datum.i] / this.max) * (this.h - 10));

    this._bar(i).classed('swap', true);
    this._bar(j).classed('swap', true);
  }

  _markSorted(idx) {
    this.sortedIdx.add(idx);
    this._bar(idx).classed('compare', false).classed('swap', false).classed('sorted', true);
  }

  _finalize(d) {
    if (Array.isArray(d.array)) this.array = d.array.slice();
    this.svg.selectAll('rect.bar').classed('compare', false).classed('swap', false).classed('sorted', true);
  }
}
