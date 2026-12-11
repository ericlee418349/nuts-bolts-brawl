/*
 * 輸入：把三組鍵盤分區與最多四支手把統一成「裝置」，
 * 每個裝置輸出 { left, right, up, down, actions[4] } 與本幀剛按下的 edges。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const STICK_X = 0.45;
  const STICK_UP = -0.7;
  const STICK_DOWN = 0.7;
  const GP = { a: 0, b: 1, x: 2, y: 3, lb: 4, rb: 5, lt: 6, rt: 7, start: 9, up: 12, down: 13, left: 14, right: 15 };

  const blankState = () => ({ left: false, right: false, up: false, down: false, actions: new Array(PO.ACTION_COUNT).fill(false) });

  class InputManager {
    constructor(target) {
      this.held = new Set();
      this.justPressed = new Set();
      this.gameKeys = new Set();
      this.devices = [];

      PO.KEY_SCHEMES.forEach((s) => {
        this.devices.push(this.makeDevice(s.id, s.name, s.labels, s.moveHint, { keyboard: s }));
        [s.left, s.right, s.up, s.down, ...s.actions.flat()].forEach((c) => this.gameKeys.add(c));
      });
      for (let i = 0; i < PO.MAX_GAMEPADS; i++) {
        this.devices.push(this.makeDevice(`gp${i}`, `手把 ${i + 1}`, PO.GAMEPAD_LABELS, PO.GAMEPAD_HINT, { gamepad: i }));
      }

      if (target) {
        target.addEventListener('keydown', (e) => {
          if (InputManager.isFormField(e.target)) return;
          if (this.gameKeys.has(e.code) || e.code === PO.GLOBAL_KEYS.tuning) e.preventDefault();
          if (!e.repeat) this.justPressed.add(e.code);
          this.held.add(e.code);
        });
        target.addEventListener('keyup', (e) => this.held.delete(e.code));
        target.addEventListener('blur', () => this.held.clear());
      }
    }

    makeDevice(id, name, labels, hint, source) {
      return {
        id, name, labels, hint, ...source,
        connected: !!source.keyboard,
        cur: blankState(), prev: blankState(), edges: blankState(),
        startEdge: false, prevStart: false,
      };
    }

    device(id) {
      return this.devices.find((d) => d.id === id);
    }

    /** 每幀呼叫一次：更新所有裝置狀態與 edges。 */
    poll() {
      const pads = typeof navigator !== 'undefined' && navigator.getGamepads ? navigator.getGamepads() : [];
      this.devices.forEach((d) => {
        d.prev = d.cur;
        let start = false;
        if (d.keyboard) {
          d.cur = this.readKeyboard(d.keyboard);
        } else {
          const pad = pads[d.gamepad];
          d.connected = !!(pad && pad.connected);
          d.cur = d.connected ? this.readGamepad(pad) : blankState();
          start = d.connected && !!(pad.buttons[GP.start] && pad.buttons[GP.start].pressed);
        }
        d.edges = {
          left: d.cur.left && !d.prev.left,
          right: d.cur.right && !d.prev.right,
          up: d.cur.up && !d.prev.up,
          down: d.cur.down && !d.prev.down,
          actions: d.cur.actions.map((v, k) => v && !d.prev.actions[k]),
        };
        d.startEdge = start && !d.prevStart;
        d.prevStart = start;
      });
      this.frameJust = this.justPressed;
      this.justPressed = new Set();
    }

    readKeyboard(s) {
      const h = this.held;
      return {
        left: h.has(s.left), right: h.has(s.right), up: h.has(s.up), down: h.has(s.down),
        actions: s.actions.map((c) => (Array.isArray(c) ? c.some((k) => h.has(k)) : h.has(c))),
      };
    }

    readGamepad(pad) {
      const btn = (i) => !!(pad.buttons[i] && pad.buttons[i].pressed);
      const ax = pad.axes[0] || 0, ay = pad.axes[1] || 0;
      return {
        left: ax < -STICK_X || btn(GP.left),
        right: ax > STICK_X || btn(GP.right),
        up: ay < STICK_UP || btn(GP.up) || btn(GP.lb) || btn(GP.rb) || btn(GP.rt),
        down: ay > STICK_DOWN || btn(GP.down) || btn(GP.lt),
        actions: [btn(GP.a), btn(GP.b), btn(GP.x), btn(GP.y)],
      };
    }

    pressed(code) {
      return !!(this.frameJust && this.frameJust.has(code));
    }

    anyStart() {
      return this.devices.some((d) => d.startEdge);
    }

    static blank() {
      return blankState();
    }

    /** 在大廳輸入數字時不要被當成遊戲按鍵（例如數字鍵盤是玩家 3 的動作鍵）。 */
    static isFormField(el) {
      if (!el) return false;
      if (el.tagName === 'SELECT' || el.tagName === 'TEXTAREA') return true;
      return el.tagName === 'INPUT' && (el.type === 'number' || el.type === 'text');
    }
  }

  PO.InputManager = InputManager;
})();
