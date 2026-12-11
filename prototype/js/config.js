/* 全域常數：按鍵配置、顏色、字型與小工具。影響玩法的數值都在 tuning.js。 */
var PO = (globalThis.PO = globalThis.PO || {});

PO.ACTION_COUNT = 4;

PO.KEY_COLORS = ['#2fcf6a', '#ff4d5e', '#3d8bff', '#ffc23d'];

PO.PLAYER_COLORS = ['#ff8c42', '#2fc6ff', '#ff5fa2', '#b48cff'];
PO.PLAYER_NAMES = ['P1', 'P2', 'P3', 'P4'];

PO.KEY_SCHEMES = [
  {
    id: 'kb1', name: '鍵盤左',
    left: 'KeyA', right: 'KeyD', up: 'KeyW', down: 'KeyS',
    actions: ['KeyQ', 'KeyE', 'KeyR', 'KeyF'],
    labels: ['Q', 'E', 'R', 'F'],
    moveHint: 'A/D 移動　W 跳　S 撿/切換',
  },
  {
    id: 'kb2', name: '鍵盤中',
    left: 'KeyJ', right: 'KeyL', up: 'KeyI', down: 'KeyK',
    actions: ['KeyU', 'KeyO', 'KeyP', 'Semicolon'],
    labels: ['U', 'O', 'P', ';'],
    moveHint: 'J/L 移動　I 跳　K 撿/切換',
  },
  {
    id: 'kb3', name: '鍵盤右',
    left: 'ArrowLeft', right: 'ArrowRight', up: 'ArrowUp', down: 'ArrowDown',
    // 每個動作鍵可以有多個按鍵：沒有數字鍵盤的筆電用 , . / 和右 Shift
    actions: [['Numpad1', 'Comma'], ['Numpad2', 'Period'], ['Numpad3', 'Slash'], ['Numpad0', 'ShiftRight']],
    labels: [',', '.', '/', '⇧'],
    moveHint: '←/→ 移動　↑ 跳　↓ 撿/切換（動作鍵 , . / 右Shift，或數字鍵盤 1 2 3 0）',
  },
];

PO.GAMEPAD_LABELS = ['A', 'B', 'X', 'Y'];
PO.GAMEPAD_HINT = '左搖桿/十字鍵 移動　RB/LB/↑ 跳　↓/LT 撿/切換';
PO.MAX_GAMEPADS = 4;

PO.GLOBAL_KEYS = { skip: 'Enter', pause: 'Escape', tuning: 'F2' };

PO.FONT = '"Microsoft JhengHei", "Noto Sans TC", "PingFang TC", sans-serif';

PO.util = {
  clamp: (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v),
  lerp: (a, b, t) => a + (b - a) * t,
  normAngle: (a) => Math.atan2(Math.sin(a), Math.cos(a)),
  shade(hex, amount) {
    const n = parseInt(hex.slice(1), 16);
    const mix = (c) => Math.round(PO.util.clamp(amount < 0 ? c * (1 + amount) : c + (255 - c) * amount, 0, 255));
    const r = mix((n >> 16) & 255), g = mix((n >> 8) & 255), b = mix(n & 255);
    return `rgb(${r},${g},${b})`;
  },
  mixHex(hexA, hexB, t) {
    const a = parseInt(hexA.slice(1), 16), b = parseInt(hexB.slice(1), 16);
    const ch = (s) => Math.round(PO.util.lerp((a >> s) & 255, (b >> s) & 255, t));
    return `rgb(${ch(16)},${ch(8)},${ch(0)})`;
  },
};
