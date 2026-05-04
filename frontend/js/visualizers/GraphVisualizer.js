// GraphVisualizer.js
// -----------------------------------------------------------------------------
// Force-directed node-link diagram. Layout positions are owned by D3's
// d3.forceSimulation; the visualizer just toggles per-node / per-edge classes
// in response to traversal events.
// -----------------------------------------------------------------------------
import { BaseVisualizer } from './BaseVisualizer.js';

export class GraphVisualizer extends BaseVisualizer {
  constructor(svg, opts) {
    super(svg, opts);
    this.sim = null;
    this.nodes = [];
    this.links = [];
  }

  apply(ev, { animate } = { animate: true }) {
    const d = ev.payload || {};
    switch (ev.type) {
      case 'init':           return this._init(d);
      case 'discover':       return this._setNodeClass(d.node, 'discovered');
      case 'visit':          return this._setNodeClass(d.node, 'visited');
      case 'edge_traverse':  return this._flashEdge(d.u, d.v, animate);
      case 'done':           return;
      default: return;
    }
  }

  _init(d) {
    this.clear();
    const w = +this.svg.attr('width');
    const h = +this.svg.attr('height');

    this.nodes = (d.nodes || []).map((n) => ({ ...n }));
    this.links = (d.edges || []).map((e) => ({ ...e }));

    const linkSel = this.svg.append('g').attr('class', 'links')
      .selectAll('line').data(this.links).enter().append('line')
        .attr('class', 'link');

    const nodeSel = this.svg.append('g').attr('class', 'nodes')
      .selectAll('g').data(this.nodes, (n) => n.id).enter().append('g')
        .attr('class', 'node').attr('data-id', (n) => n.id);
    nodeSel.append('circle').attr('r', 14);
    nodeSel.append('text').attr('text-anchor', 'middle').attr('dy', '0.35em')
      .text((n) => n.id);

    this.sim = d3.forceSimulation(this.nodes)
      .force('link', d3.forceLink(this.links).id((n) => n.id).distance(70))
      .force('charge', d3.forceManyBody().strength(-180))
      .force('center', d3.forceCenter(w / 2, h / 2))
      .force('collide', d3.forceCollide().radius(20))
      .on('tick', () => {
        linkSel
          .attr('x1', (l) => l.source.x).attr('y1', (l) => l.source.y)
          .attr('x2', (l) => l.target.x).attr('y2', (l) => l.target.y);
        nodeSel.attr('transform', (n) => `translate(${n.x},${n.y})`);
      });

    if (typeof d.source === 'number') {
      this._setNodeClass(d.source, 'frontier');
    }
  }

  _setNodeClass(id, cls) {
    const sel = this.svg.select(`g.node[data-id="${id}"]`);
    if (sel.empty()) return;
    sel.classed('discovered', cls === 'discovered' || sel.classed('discovered'));
    sel.classed('visited',    cls === 'visited');
    sel.classed('frontier',   cls === 'frontier');
  }

  _flashEdge(u, v, animate) {
    const link = this.svg.select('g.links').selectAll('line')
      .filter((l) => (l.source.id === u && l.target.id === v) ||
                     (l.source.id === v && l.target.id === u));
    if (link.empty()) return;
    link.classed('active', true);
    if (animate) {
      link.transition().duration(this.duration(300)).on('end', function () {
        d3.select(this).classed('active', false);
      });
    } else {
      link.classed('active', false);
    }
  }
}
