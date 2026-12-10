/* 全域設定與可調參數。所有數值集中在這裡，方便試玩時調整手感。 */
var PO = (globalThis.PO = globalThis.PO || {});

PO.CONFIG = {
  physicsHz: 120,
  maxStepsPerFrame: 8,
  velocityIterations: 14,
  positionIterations: 6,
  gravity: 18,
  maxLinearSpeed: 32,
  maxAngularSpeed: 45,
  maxParts: 16,
  massRatioLimit: 1.5,

  breakMultiplier: 1,
  motorMultiplier: 1,
  breakGraceSeconds: 0.6,
  breakCooldownSeconds: 0.25,
  hitstopSeconds: 0.04,
  respawnDelay: 1.5,
  scavengeHoldSeconds: 1,
  scavengeRadius: 2.4,
  maxDebrisClusters: 24,
  lastHitMemorySeconds: 4,

  core: {
    radius: 0.5,
    density: 2,
    friction: 0.9,
    moveAccel: 16,
    airAccelRatio: 0.45,
    maxMoveSpeed: 7,
    jumpSpeed: 8,
    jumpCooldown: 1.5,
    selfRightAngle: 1.2,
    selfRightSpeed: 4,
  },

  durations: {
    build: 60,
    rebuild: 25,
    event: 60,
    countdown: 3,
    outro: 2.5,
    vote: 20,
    voteReveal: 3,
    finishRush: 10,
  },

  budget: { initial: 12, perRound: 6, unlimited: false },

  replay: { hz: 20, bufferSeconds: 10, clipHalfSeconds: 1.5, slowmo: 0.5 },

  events: ['bridge', 'ring', 'heist'],
  placementPoints: [3, 2, 1, 0],
};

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
    actions: ['Numpad1', 'Numpad2', 'Numpad3', 'Numpad0'],
    labels: ['1', '2', '3', '0'],
    moveHint: '←/→ 移動　↑ 跳　↓ 撿/切換（動作鍵在數字鍵盤）',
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
