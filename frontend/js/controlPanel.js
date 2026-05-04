// controlPanel.js
// -----------------------------------------------------------------------------
// Wires DOM controls to outgoing WebSocket commands. No D3 here — pure UI.
// -----------------------------------------------------------------------------

export function bindControlPanel({ ws, onAlgoChange, getSpeed, setSpeed }) {
  const $ = (id) => document.getElementById(id);

  $('btn-start').addEventListener('click', () => {
    let params = {};
    try { params = JSON.parse($('algo-params').value || '{}'); }
    catch (e) { alert('Params must be valid JSON: ' + e.message); return; }
    const algorithm = $('algo-select').value;
    onAlgoChange(algorithm);
    ws.send({ cmd: 'start', algorithm, params });
  });
  $('btn-stop').addEventListener('click',   () => ws.send({ cmd: 'stop' }));
  $('btn-pause').addEventListener('click',  () => ws.send({ cmd: 'pause' }));
  $('btn-resume').addEventListener('click', () => ws.send({ cmd: 'resume' }));
  $('btn-step').addEventListener('click',   () => ws.send({ cmd: 'step', n: 1 }));

  const speed = $('speed');
  const speedLabel = $('speed-label');
  const updateSpeed = () => {
    const v = parseFloat(speed.value);
    setSpeed(v);
    speedLabel.textContent = v.toFixed(2) + 'x';
    ws.send({ cmd: 'speed', value: v });
  };
  speed.addEventListener('input', updateSpeed);
  updateSpeed();

  // Pre-fill sensible default params per algorithm.
  const defaults = {
    bubble_sort: { size: 24, seed: 42 },
    bfs:         { n: 12, m: 18, source: 0, seed: 7 },
    bst_insert:  { size: 12, seed: 11 },
  };
  const sel = $('algo-select');
  const refreshDefaults = () => {
    $('algo-params').value = JSON.stringify(defaults[sel.value] ?? {}, null, 2);
  };
  sel.addEventListener('change', refreshDefaults);
  refreshDefaults();
}
