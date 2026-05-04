// main.js
// -----------------------------------------------------------------------------
// Entry point. Wires:
//   WsClient ──incoming events──▶ StepQueue ──drain loop──▶ Visualizer
//   ControlPanel ──outgoing cmds──▶ WsClient
// -----------------------------------------------------------------------------
import { WsClient } from './wsClient.js';
import { StepQueue } from './stepQueue.js';
import { bindControlPanel } from './controlPanel.js';
import { SortingVisualizer } from './visualizers/SortingVisualizer.js';
import { GraphVisualizer }   from './visualizers/GraphVisualizer.js';
import { TreeVisualizer }    from './visualizers/TreeVisualizer.js';

const $ = (id) => document.getElementById(id);
const svg = d3.select('#canvas');

let speed = 1.0;
const getSpeed = () => speed;
const setSpeed = (v) => { speed = v; };

// Pick visualizer based on the algorithm id (must agree with C++ category()).
const VISUALIZERS = {
  bubble_sort: SortingVisualizer,
  bfs:         GraphVisualizer,
  bst_insert:  TreeVisualizer,
};

let visualizer = null;
const queue = new StepQueue({ visualizer: null, getSpeed });

function selectVisualizer(algo) {
  const Cls = VISUALIZERS[algo];
  if (!Cls) {
    console.warn('No visualizer for', algo);
    return;
  }
  visualizer = new Cls(svg, { getSpeed });
  visualizer.clear();
  queue.reset();
  queue.setVisualizer(visualizer);
}

// --- WebSocket -------------------------------------------------------------
const wsUrl = (location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/ws';
const ws = new WsClient(wsUrl);

ws.addEventListener('status', (e) => {
  const s = $('status');
  s.textContent = e.detail;
  s.className = 'status ' + e.detail;
});

ws.addEventListener('message', (e) => {
  const msg = e.detail;
  if (!msg || !msg.type) return;
  if (msg.type === 'ack' || msg.type === 'list' || msg.type === 'error') {
    if (msg.type === 'error') console.error('server error', msg.payload);
    return;
  }
  // Otherwise it's a StepEvent.
  queue.push(msg);
  $('seq').textContent       = queue.lastSeq();
  $('qlen').textContent      = queue.size();
  $('last-type').textContent = msg.type;
});

// Periodically refresh queue length display (cheap).
setInterval(() => { $('qlen').textContent = queue.size(); }, 250);

// --- Controls --------------------------------------------------------------
bindControlPanel({
  ws,
  onAlgoChange: selectVisualizer,
  getSpeed,
  setSpeed,
});

// Default visualizer matches the default algorithm in the dropdown.
selectVisualizer($('algo-select').value);
