/*
 * 無畫面批次模擬器（規格 3.2 的原型版 po_sim）：
 *   node tools/balance-sim.js <mode> <count> [shard] [shardCount] > out.jsonl
 * mode：
 *   ffa     4 台原型機體（3.3 節）自由混戰，每個項目各 count 場，Utility 機器人
 *   skill   同上，但每場隨機 2 台用 Utility、2 台用 Masher，量測技巧差距
 *   random  4 台隨機藍圖（隨便拼，12 點內）混戰，量測零件使用熵與各零件勝率
 *   solo    單人：隨機藍圖在窄橋 10 秒前進距離、只有核心跑完窄橋
 * 環境變數 PO_TUNE 可以覆蓋 js/tuning.js 裡任何一個數值（路徑用點分隔，例：PO_TUNE="parts.wheel.speed=20"）；
 * 舊的 PO_HIT_SCALE、PO_CONFIG、PO_BREAK_MUL 仍可用。
 * 每一行是一場的 JSON。同一個 seed 一定跑出同樣結果（Math.random 換成種子化的亂數）。
 */
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const root = path.join(__dirname, '..');
const planck = require(path.join(root, 'lib', 'planck.min.js'));
const M = Object.create(null);
Object.getOwnPropertyNames(Math).forEach((k) => { M[k] = Math[k]; });
let rngState = 1;
M.random = () => {
  rngState = (rngState + 0x6d2b79f5) | 0;
  let t = rngState;
  t = Math.imul(t ^ (t >>> 15), t | 1);
  t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};
const seedRng = (s) => { rngState = s | 0; for (let i = 0; i < 4; i++) M.random(); };

const context = vm.createContext({ console, Math: M, JSON, Map, Set, Number, Array, Object, Infinity, NaN, String });
context.globalThis = context;
context.planck = planck;
context.window = { devicePixelRatio: 1, innerWidth: 1280, innerHeight: 720 };
['tuning', 'config', 'parts', 'blueprint', 'sim', 'rig', 'levels', 'replay', 'input', 'audio', 'effects', 'render', 'build', 'game', 'ui']
  .forEach((name) => vm.runInContext(fs.readFileSync(path.join(root, 'js', `${name}.js`), 'utf8'), context, { filename: `${name}.js` }));

const PO = context.PO;
const C = PO.CONFIG;
const BP = PO.Blueprint;
C.durations.outro = 0.05;
if (process.env.PO_BREAK_MUL) C.breakMultiplier = Number(process.env.PO_BREAK_MUL); // 耐打度實驗
// 例：PO_HIT_SCALE="rig=0.5,debris=0.3"，覆蓋 CONFIG.hitScale 的個別倍率
// 例：PO_CONFIG="breakCooldownSeconds=1"，覆蓋 CONFIG 的頂層數值
// 例：PO_TUNE="core.maxMoveSpeed=8,parts.wheel.speed=20,levels.ring.shrinkRate=0.2"，覆蓋 js/tuning.js 裡任何一個數值
PO.tuning.applyString(process.env.PO_TUNE);
(process.env.PO_CONFIG || '').split(',').filter(Boolean).forEach((kv) => { const [k, v] = kv.split('='); C[k] = Number(v); });
(process.env.PO_HIT_SCALE || '').split(',').filter(Boolean).forEach((kv) => { const [k, v] = kv.split('='); C.hitScale[k] = Number(v); });
const DT = 1 / 60;
const EVENTS = ['bridge', 'ring', 'heist'];

/* ───────── 機體原型（核心插槽：0 右、2 上、4 左、6 下，5/7 是左下、右下） ───────── */

function node(type, bind = [0, 0, 0, 0], kids = {}) {
  const n = BP.createNode(type);
  n.bind = bind.slice();
  Object.entries(kids).forEach(([s, c]) => { n.children[+s] = c; });
  return n;
}
function core(kids) {
  const c = BP.createCore();
  Object.entries(kids).forEach(([s, n]) => { c.children[+s] = n; });
  return c;
}

// keys：每顆動作鍵的按法。fwd/back = 想往右/左走時按；near = 對手或球在 3 公尺內時連打；
// hold = 一直按；pulse:週期:比例；stuck = 卡住時按；off = 不用。
const ARCHETYPES = {
  speed: { name: '速度型', keys: ['fwd', 'back', 'near', 'off'],
    bp: () => core({ 5: node('wheel', [1, -1, 0, 0]), 7: node('wheel', [1, -1, 0, 0]), 0: node('spinner', [0, 0, 1, 0]), 2: node('paddle', [0, 0, 1, 0]), 4: node('anchor') }) },
  heavy: { name: '重裝型', keys: ['near', 'pulse:1.6:0.5', 'fwd', 'back'],
    bp: () => core({ 6: node('anchor'), 4: node('anchor'), 0: node('paddle', [1, 0, 0, 0]), 2: node('paddle', [0, -1, 0, 0]), 5: node('wheel', [0, 0, 1, -1]), 7: node('wheel', [0, 0, 1, -1]), 3: node('arm', [0, 1, 0, 0]) }) },
  flyer: { name: '飛行型', keys: ['leap', 'near', 'stuck', 'off'], play: { leap: 'sustain' },
    bp: () => core({ 6: node('thruster', [1, 0, 1, 0]), 5: node('thruster', [1, 0, 0, 0]), 7: node('thruster', [1, 0, 0, 0]), 0: node('paddle', [0, 1, 0, 0]) }) },
  bouncer: { name: '彈跳型', keys: ['leap', 'near', 'stuck', 'off'], play: { leap: 'tap' },
    bp: () => core({ 6: node('piston', [1, 0, 1, 0]), 5: node('piston', [1, 0, 0, 0]), 7: node('piston', [1, 0, 0, 0]), 0: node('piston', [0, 1, 0, 0]), 4: node('piston', [0, 1, 0, 0]), 2: node('spinner', [0, 1, 0, 0]), 1: node('arm', [0, 1, 0, 0]), 3: node('anchor') }) },
  grabber: { name: '抓取型', keys: ['near', 'pulse:1.4:0.5', 'fwd', 'back'], play: { carry: true },
    bp: () => core({ 0: node('claw', [1, 0, 0, 0]), 1: node('arm', [0, 1, 0, 0], { 0: node('claw', [1, 0, 0, 0]) }), 5: node('wheel', [0, 0, 1, -1]), 7: node('wheel', [0, 0, 1, -1]), 4: node('paddle', [0, 1, 0, 0]) }) },
  spinner: { name: '旋轉型', keys: ['hold', 'fwd', 'back', 'off'],
    bp: () => core({ 0: node('spinner', [1, 0, 0, 0]), 4: node('spinner', [-1, 0, 0, 0]), 2: node('spinner', [1, 0, 0, 0]), 5: node('wheel', [0, 1, -1, 0]), 7: node('wheel', [0, 1, -1, 0]), 6: node('anchor') }) },
  crawler: { name: '爬行型', keys: ['pulse:0.8:0.5', 'pulse:0.8:0.5', 'near', 'stuck'],
    bp: () => core({ 5: node('arm', [1, -1, 0, 0], { 0: node('arm', [0, 1, 0, 0]) }), 7: node('arm', [-1, 1, 0, 0], { 0: node('arm', [1, 0, 0, 0]) }), 0: node('paddle', [0, 0, 1, 0]), 6: node('piston', [0, 0, 0, 1]), 2: node('claw', [0, 0, 1, 0]) }) },
  allOne: { name: '全綁一鍵', keys: ['hold', 'off', 'off', 'off'],
    bp: () => core({ 5: node('wheel', [1, 0, 0, 0]), 7: node('wheel', [1, 0, 0, 0]), 0: node('spinner', [1, 0, 0, 0]), 2: node('paddle', [1, 0, 0, 0]), 6: node('piston', [1, 0, 0, 0]), 4: node('arm', [1, 0, 0, 0]) }) },
  coreOnly: { name: '只有核心', keys: ['off', 'off', 'off', 'off'], bp: () => BP.createCore() },
};
const ARCH_IDS = Object.keys(ARCHETYPES);

function cost(bp) {
  let c = 0;
  BP.forEach(bp, (n) => { if (n.type !== 'core') c += PO.PARTS[n.type].cost; });
  return c;
}

/* ───────── 隨機藍圖（隨便拼：預算 12、上限 16 個零件、隨機綁鍵與方向） ───────── */

function randomBlueprint() {
  const root = BP.createCore();
  let budget = C.budget.initial;
  const types = PO.PART_ORDER;
  for (let tries = 0; tries < 40 && budget > 0; tries++) {
    if (BP.countParts(root) > 0 && M.random() < 0.08) break;
    const slots = BP.listSlots(root).filter((s) => !s.parent.children[s.socket]);
    if (!slots.length) break;
    const slot = slots[Math.floor(M.random() * slots.length)];
    const afford = types.filter((t) => PO.PARTS[t].cost <= budget);
    if (!afford.length) break;
    const type = afford[Math.floor(M.random() * afford.length)];
    const n = BP.createNode(type);
    if (PO.isActuated(type)) {
      const k = Math.floor(M.random() * 4);
      n.bind[k] = PO.PARTS[type].polar && M.random() < 0.5 ? -1 : 1;
    }
    slot.parent.children[slot.socket] = n;
    budget -= PO.PARTS[type].cost;
    if (BP.countParts(root) >= C.maxParts) break;
  }
  return root;
}
const GENERIC_KEYS = ['pulse:1.0:0.5', 'pulse:1.3:0.5', 'pulse:1.7:0.5', 'pulse:2.1:0.5'];

/* ───────── 機器人 ───────── */

const blank = () => ({ left: false, right: false, up: false, down: false, actions: [false, false, false, false] });

// 窄橋的路況：前方 1.6 公尺內有缺口、或擺錘正在前方低處擋路。
function bridgeSituation(lv, p) {
  const gapAhead = (lv.gaps || []).some(([x0]) => x0 - p.x > -0.2 && x0 - p.x < 1.6);
  const overGap = (lv.gaps || []).some(([x0, x1]) => p.x > x0 - 0.2 && p.x < x1 + 0.3);
  // 擺錘：在擺動範圍外等；已經進入範圍就別停。
  let pendulumBlocks = false;
  (lv.pendulums || []).forEach(({ body, px }) => {
    const ahead = px - p.x;
    if (ahead < 6 || ahead > 8.5) return; // 擺錘最遠擺到樞軸前約 5.4 公尺，加上機體高度，等待點要在範圍外
    // 擺錘從近端開始往遠端擺時出發，跟在它後面，等它擺回來時已經過了低點範圍
    const followIt = body.getAngle() < -0.2 && body.getAngularVelocity() > 0;
    if (!followIt) pendulumBlocks = true;
  });
  const pendulumNear = (lv.pendulums || []).some(({ px }) => px - p.x > -1 && px - p.x < 5);
  return { gapAhead, overGap, pendulumBlocks, pendulumNear };
}

// 抓取爪：看藍圖找出哪顆鍵控制爪子，以及目前是否抓住某個物體。
function clawState(rig) {
  const claws = rig.insts.filter((i) => i.grip);
  if (!claws.length) return null;
  const key = claws[0].node.bind.findIndex((b) => b !== 0);
  if (key < 0) return null;
  const closed = claws.some((c) => c.grip.closed);
  const holding = (body) => claws.some((c) => c.grip.joint && (c.grip.joint.getBodyB() === body || c.grip.joint.getBodyA() === body));
  const holdingAny = claws.some((c) => c.grip.joint);
  return { key, closed, holding, holdingAny };
}

// Utility 機器人。keys 是每顆動作鍵的按法；play 是這個流派特有的打法：
//   leap：缺口前、擺錘擋路時按「leap」鍵跳過去（彈跳型、飛行型）
//   carry：皇冠搶奪時用爪子抓球帶進門；旋轉擂台有人靠近時抓地板穩住（抓取型）
// 所有 Utility 都會的基本功：窄橋上等擺錘、缺口前跳、卡住時跳。
function makeUtility(keys, play = {}) {
  const mem = { stuck: 0, lastX: null, jumpCd: 0, clawPressed: false, clawTimer: 0, calm: 0 };
  return (game, s, t) => {
    const out = blank();
    if (!s.rig || !s.rig.alive) return out;
    const p = s.rig.corePosition();
    const lv = game.level;
    let tx = p.x + 50;
    let near = false;
    let leap = false;
    let wantClaw = null; // true/false = 要爪子合上/打開；null = 照 keys 的按法
    const others = game.states.filter((o) => o !== s && o.rig && o.rig.alive);
    const nearest = others.map((o) => o.rig.corePosition()).sort((a, b) => Math.abs(a.x - p.x) - Math.abs(b.x - p.x))[0];
    const claw = clawState(s.rig);
    if (game.eventId === 'ring') {
      const half = lv.platformHalf - 1.2;
      tx = nearest ? Math.max(-half, Math.min(half, nearest.x)) : 0;
      near = !!nearest && Math.hypot(nearest.x - p.x, nearest.y - p.y) < 3;
      if (play.carry && claw) {
        mem.calm = near ? 0 : mem.calm + DT;
        if (near && Math.hypot(nearest.x - p.x, nearest.y - p.y) < 2.2) wantClaw = true;
        else if (mem.calm > 1) wantClaw = false;
      }
    } else if (game.eventId === 'heist') {
      const ballBody = lv.ball;
      const b = ballBody.getPosition();
      const dir = b.x >= 0 ? 1 : -1;
      tx = (p.x - b.x) * dir > -0.5 ? b.x - dir * 2.2 : b.x + dir * 0.5;
      near = Math.hypot(b.x - p.x, b.y - p.y) < 3;
      if (b.y > p.y + 1.8 && Math.abs(b.x - p.x) < 2.5) out.up = mem.jumpCd <= 0;
      if (play.carry && claw) {
        if (claw.holding(ballBody)) {
          // 抓著球跑到球門前放開，再從後面推進去（抓著會把球拖在身後，球進不了門）
          tx = dir * 19;
          wantClaw = Math.abs(b.x) < 11;
        } else if (Math.abs(b.x) > 10) {
          tx = (p.x - b.x) * dir > -0.5 ? b.x - dir * 2.2 : b.x + dir * 0.5; // 跟一般機體一樣推球
          wantClaw = false;
        } else {
          tx = b.x;
          const d = Math.hypot(b.x - p.x, b.y - p.y);
          if (claw.closed) {
            mem.clawTimer += DT;
            if (mem.clawTimer > 0.6) wantClaw = false; // 抓空或抓到地板，放開重來
          } else {
            mem.clawTimer = 0;
            if (d < 1.7) wantClaw = true;
          }
        }
      }
    } else {
      near = !!nearest && Math.hypot(nearest.x - p.x, nearest.y - p.y) < 3;
      const sit = bridgeSituation(lv, p);
      // 飛行型不等擺錘，直接從錘頭上方飛過（細桿不碰撞）；其他機體在範圍外等
      if (sit.pendulumBlocks && !sit.overGap && play.leap !== 'sustain') tx = p.x;
      if (sit.gapAhead && mem.jumpCd <= 0) out.up = true;
      leap = sit.gapAhead || (play.leap === 'sustain' && (sit.overGap || sit.pendulumNear));
    }
    const wantR = tx > p.x + 0.4;
    const wantL = tx < p.x - 0.4;
    out.right = wantR;
    out.left = wantL;
    const vx = mem.lastX == null ? 0 : (p.x - mem.lastX) / DT;
    mem.lastX = p.x;
    mem.stuck = (wantR || wantL) && Math.abs(vx) < 0.5 ? mem.stuck + DT : 0;
    mem.jumpCd -= DT;
    if (mem.stuck > 0.6 && mem.jumpCd <= 0) out.up = true;
    if (out.up) mem.jumpCd = 1.6;
    keys.forEach((mode, k) => {
      let on = false;
      if (mode === 'hold') on = true;
      else if (mode === 'fwd') on = wantR;
      else if (mode === 'back') on = wantL;
      else if (mode === 'near') on = near && (t % 0.7) < 0.35;
      else if (mode === 'stuck') on = mem.stuck > 0.3;
      else if (mode === 'leap') on = leap;
      else if (mode.startsWith('pulse:')) { const [, per, duty] = mode.split(':').map(Number); on = ((t + k * 0.21) % per) < per * duty; }
      out.actions[k] = on;
    });
    if (claw && wantClaw !== null) {
      // 爪子是「按一下切換」，所以只在想要的狀態和現在不同時送出一次按下
      const press = wantClaw !== claw.closed && !mem.clawPressed;
      out.actions[claw.key] = press;
      mem.clawPressed = press;
    } else if (claw) {
      mem.clawPressed = out.actions[claw.key];
    }
    if (s.nearCluster && !near) out.down = true;
    return out;
  };
}

function makeMasher() {
  let cur = blank();
  let next = 0;
  return (game, s, t) => {
    if (t >= next) {
      next = t + 1 / 3;
      const r = () => M.random() < 0.3;
      cur = { left: r(), right: r(), up: r(), down: r(), actions: [r(), r(), r(), r()] };
    }
    return cur;
  };
}

/* ───────── 跑一場 ───────── */

function runEvent(eventId, entries, seed) {
  seedRng(seed);
  const input = new PO.InputManager(null);
  const game = new PO.Game(input);
  entries.forEach((e, i) => game.join(input.devices[i]));
  game.players.forEach((p, i) => { p.blueprint = BP.clone(entries[i].bp); });
  const start = entries.map((e) => BP.countParts(e.bp));
  game.eventOrder = [eventId];
  game.round = 0;
  game.enterEvent(eventId);
  const bots = entries.map((e) => e.bot);
  const breaks = entries.map(() => 0);
  const lastRig = entries.map(() => null);
  const stuck = entries.map(() => 0);
  const lastPos = entries.map(() => null);
  let playTime = 0;
  let frames = 0;
  while (game.phase === 'event' && frames < 60 * 90) {
    input.poll();
    const t = game.sim ? game.sim.time : 0;
    game.states.forEach((s, i) => {
      s.player.device.cur = bots[i](game, s, t);
      if (s.rig !== lastRig[i]) {
        if (lastRig[i]) breaks[i] += lastRig[i].breakEvents;
        lastRig[i] = s.rig;
      }
      if (game.sub === 'play' && s.rig && s.rig.alive && !s.finished) {
        const p = s.rig.corePosition();
        if (lastPos[i] && Math.hypot(p.x - lastPos[i].x, p.y - lastPos[i].y) / DT < 0.3) stuck[i] += DT;
        lastPos[i] = { x: p.x, y: p.y };
      }
    });
    if (game.sub === 'play') playTime += DT;
    game.update(DT);
    frames++;
  }
  game.states.forEach((s, i) => { if (s.rig && s.rig === lastRig[i]) breaks[i] += s.rig.breakEvents; });
  const rows = game.lastResults ? game.lastResults.rows : [];
  return entries.map((e, i) => {
    const s = game.states[i];
    const bp = s.blueprint; // 本場的藍圖副本（斷肢與撿到的零件都記在這裡）
    let picked = 0;
    BP.forEach(bp, (n) => { if (n.free && n.type !== 'core') picked++; });
    const parts = [];
    BP.forEach(e.bp, (n) => { if (n.type !== 'core') parts.push(n.type); });
    return {
      arch: e.arch, bot: e.botName, place: rows.findIndex((r) => r.idx === i), parts, cost: cost(e.bp),
      start: start[i], end: BP.countParts(bp), picked, breaks: breaks[i],
      progress: s.progress, finished: !!s.finished, lives: s.lives, kos: s.kos, goals: s.goals,
      stuckFrac: playTime > 0 ? stuck[i] / playTime : 0,
    };
  }).map((r) => ({ ...r, playTime }));
}

/* ───────── 工作清單 ───────── */

function pick(arr, n) {
  const a = arr.slice();
  for (let i = a.length - 1; i > 0; i--) { const j = Math.floor(M.random() * (i + 1)); [a[i], a[j]] = [a[j], a[i]]; }
  return a.slice(0, n);
}

function jobs(mode, count) {
  const list = [];
  EVENTS.forEach((ev, e) => {
    for (let m = 0; m < count; m++) list.push({ mode, ev, seed: 1000003 * (e + 1) + m * 7919 + mode.length * 31 });
  });
  if (mode === 'solo') {
    list.length = 0;
    for (let m = 0; m < count; m++) list.push({ mode, ev: 'bridge', seed: 77 + m * 131 });
  }
  return list;
}

function runJob(job) {
  seedRng(job.seed);
  if (job.mode === 'ffa' || job.mode === 'skill') {
    const archs = pick(ARCH_IDS, 4);
    const mashers = job.mode === 'skill' ? new Set(pick([0, 1, 2, 3], 2)) : new Set();
    const entries = archs.map((a, i) => ({
      arch: a, bp: ARCHETYPES[a].bp(),
      botName: mashers.has(i) ? 'masher' : 'utility',
      bot: mashers.has(i) ? makeMasher() : makeUtility(ARCHETYPES[a].keys, ARCHETYPES[a].play),
    }));
    return { ...job, players: runEvent(job.ev, entries, job.seed) };
  }
  if (job.mode === 'random') {
    const entries = [0, 1, 2, 3].map(() => ({ arch: 'random', bp: randomBlueprint(), botName: 'utility', bot: makeUtility(GENERIC_KEYS) }));
    return { ...job, players: runEvent(job.ev, entries, job.seed) };
  }
  if (job.mode === 'solo') {
    const bp = randomBlueprint();
    const out = { ...job };
    // 隨機藍圖在窄橋上 10 秒能前進多遠（亂拼可玩率）
    {
      seedRng(job.seed);
      const sim = new PO.Sim({ gravity: PO.LEVELS.bridge.gravity });
      const lv = PO.LEVELS.bridge.create(sim);
      const sp = lv.spawnPoint(0);
      const rig = new PO.Rig(sim, BP.clone(bp), { playerIndex: 0, color: '#f00', x: sp.x, groundY: sp.groundY });
      const h = 1 / C.physicsHz;
      for (let i = 0; i < C.physicsHz; i++) sim.step(h);
      const x0 = rig.corePosition().x;
      const bot = makeUtility(GENERIC_KEYS);
      const fake = { eventId: 'bridge', level: lv, states: [] };
      const st = { rig, nearCluster: null };
      for (let i = 0; i < 10 * C.physicsHz; i++) { rig.input = bot(fake, st, sim.time); sim.step(h); }
      out.parts = []; BP.forEach(bp, (n) => { if (n.type !== 'core') out.parts.push(n.type); });
      out.dx10 = rig.corePosition().x - x0;
      out.corrupt = !!rig.corrupt;
    }
    // 只有核心單獨跑完整場窄橋（保底完成率）
    {
      const r = runEvent('bridge', [{ arch: 'coreOnly', bp: BP.createCore(), botName: 'utility', bot: makeUtility(ARCHETYPES.coreOnly.keys) }], job.seed);
      out.coreOnly = r[0];
    }
    return out;
  }
  throw new Error(`unknown mode ${job.mode}`);
}

if (require.main === module) {
  const [mode = 'ffa', count = '10', shard = '0', shards = '1'] = process.argv.slice(2);
  if (mode === 'costs') {
    ARCH_IDS.forEach((a) => { const bp = ARCHETYPES[a].bp(); console.log(a, ARCHETYPES[a].name, 'cost', cost(bp), 'parts', BP.countParts(bp)); });
    process.exit(0);
  }
  jobs(mode, +count).forEach((job, i) => {
    if (i % +shards !== +shard) return;
    process.stdout.write(JSON.stringify(runJob(job)) + '\n');
  });
}

module.exports = { ARCHETYPES, runEvent, makeUtility, PO };
