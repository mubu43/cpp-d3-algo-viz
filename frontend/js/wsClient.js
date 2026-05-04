// wsClient.js
// -----------------------------------------------------------------------------
// Thin WebSocket wrapper. Auto-reconnects with exponential backoff, exposes a
// tiny pub/sub for incoming messages, and a `send()` that JSON-encodes commands.
// The rest of the app never touches `WebSocket` directly.
// -----------------------------------------------------------------------------

export class WsClient extends EventTarget {
  constructor(url) {
    super();
    this.url = url;
    this._ws = null;
    this._backoff = 250;
    this._closedByUser = false;
    this._connect();
  }

  _connect() {
    this.dispatchEvent(new CustomEvent('status', { detail: 'connecting' }));
    const ws = new WebSocket(this.url);
    this._ws = ws;

    ws.onopen = () => {
      this._backoff = 250;
      this.dispatchEvent(new CustomEvent('status', { detail: 'connected' }));
    };
    ws.onclose = () => {
      this.dispatchEvent(new CustomEvent('status', { detail: 'disconnected' }));
      if (!this._closedByUser) {
        setTimeout(() => this._connect(), this._backoff);
        this._backoff = Math.min(this._backoff * 2, 5000);
      }
    };
    ws.onerror = (e) => {
      this.dispatchEvent(new CustomEvent('error', { detail: e }));
    };
    ws.onmessage = (e) => {
      let msg;
      try { msg = JSON.parse(e.data); }
      catch (err) { console.warn('bad json frame', err); return; }
      this.dispatchEvent(new CustomEvent('message', { detail: msg }));
    };
  }

  send(obj) {
    if (!this._ws || this._ws.readyState !== WebSocket.OPEN) return false;
    this._ws.send(JSON.stringify(obj));
    return true;
  }

  close() {
    this._closedByUser = true;
    if (this._ws) this._ws.close();
  }
}
