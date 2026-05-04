// TreeVisualizer.js
// -----------------------------------------------------------------------------
// Renders a BST using d3.tree() over a hierarchical layout. Each "insert" or
// "compare_node" event carries either a tree snapshot or a node id; we
// re-layout on insert and just flash classes on compare.
// -----------------------------------------------------------------------------
import { BaseVisualizer } from './BaseVisualizer.js';

export class TreeVisualizer extends BaseVisualizer {
  constructor(svg, opts) {
    super(svg, opts);
    this.root = null;
  }

  apply(ev, { animate } = { animate: true }) {
    const d = ev.payload || {};
    switch (ev.type) {
      case 'init':         return this._init();
      case 'compare_node': return this._flashCompare(d.node_id, animate);
      case 'insert':       return this._setTree(d.tree, d.path, animate);
      case 'done':         return d.tree && this._setTree(d.tree, [], animate);
      default: return;
    }
  }

  _init() {
    this.clear();
    this.root = null;
    this.svg.append('g').attr('class', 'tree-links');
    this.svg.append('g').attr('class', 'tree-nodes');
  }

  _setTree(treeJson, path, animate) {
    if (!treeJson) return;
    const w = +this.svg.attr('width');
    const h = +this.svg.attr('height');
    const root = d3.hierarchy(treeJson, (n) => n.children || []);
    const layout = d3.tree().size([w - 60, h - 60]);
    layout(root);
    root.descendants().forEach((d) => { d.x += 30; d.y += 30; });

    const dur = animate ? this.duration(300) : 0;

    // Links
    const linkSel = this.svg.select('g.tree-links').selectAll('path')
      .data(root.links(), (l) => `${l.source.data.id}-${l.target.data.id}`);
    linkSel.enter().append('path').attr('class', 'tree-link')
      .merge(linkSel)
      .transition().duration(dur)
        .attr('d', (l) =>
          `M${l.source.x},${l.source.y} C${l.source.x},${(l.source.y + l.target.y) / 2}` +
          ` ${l.target.x},${(l.source.y + l.target.y) / 2} ${l.target.x},${l.target.y}`);
    linkSel.exit().remove();

    // Nodes
    const nodeSel = this.svg.select('g.tree-nodes').selectAll('g.tree-node')
      .data(root.descendants(), (n) => n.data.id);

    const enter = nodeSel.enter().append('g')
      .attr('class', 'tree-node')
      .attr('data-id', (n) => n.data.id)
      .attr('transform', (n) => `translate(${n.x},${n.y})`);
    enter.append('circle').attr('r', 16);
    enter.append('text').text((n) => n.data.value);

    nodeSel.merge(enter)
      .transition().duration(dur)
        .attr('transform', (n) => `translate(${n.x},${n.y})`);
    nodeSel.exit().remove();

    // Mark the just-inserted node
    if (path && path.length >= 0) {
      const all = root.descendants();
      const last = all[all.length - 1];
      if (last) {
        const sel = this.svg.select(`g.tree-node[data-id="${last.data.id}"]`);
        sel.classed('inserted', true);
        if (animate) {
          sel.transition().delay(dur).duration(this.duration(200))
            .on('end', function () { d3.select(this).classed('inserted', false); });
        }
      }
    }
  }

  _flashCompare(id, animate) {
    const sel = this.svg.select(`g.tree-node[data-id="${id}"]`);
    if (sel.empty()) return;
    sel.classed('compare', true);
    if (animate) {
      sel.transition().duration(this.duration(220)).on('end', function () {
        d3.select(this).classed('compare', false);
      });
    } else {
      sel.classed('compare', false);
    }
  }
}
