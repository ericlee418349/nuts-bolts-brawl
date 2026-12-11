/*
 * 無畫面煙霧測試：node tools/smoke-test.js
 * 載入遊戲邏輯（不含 DOM），檢查零件物理穩定度、移動/跳躍、輸送帶方向、斷肢與撿零件、完整遊戲流程。
 */
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const root = path.join(__dirname, '..');
const planck = require(path.join(root, 'lib', 'planck.min.js'));
const context = vm.createContext({ console, Math, JSON, Map, Set, Number, Array, Object, Infinity, NaN, String });
context.globalThis = context;
context.planck = planck;
context.window = { devicePixelRatio: 1, innerWidth: 1280, innerHeight: 720 };

['tuning', 'config', 'parts', 'blueprint', 'sim', 'rig', 'levels', 'replay', 'input', 'audio', 'effects', 'render', 'build', 'game', 'ui']
  .forEach((name) => vm.runInContext(fs.readFileSync(path.join(root, 'js', `${name}.js`), 'utf8'), context, { filename: `${name}.js` }));

const PO = context.PO;
const C = PO.CONFIG;
const BP = PO.Blueprint;
const H = 1 / C.physicsHz;
let failures = 0;

function check(cond, msg) {
  console.log(`${cond ? 'PASS' : 'FAIL'}  ${msg}`);
  if (!cond) failures++;
}

function step(sim, seconds, each) {
  const n = Math.round(seconds / H);
  for (let i = 0; i < n; i++) {
    if (each) each(i * H);
    sim.step(H);
  }
}

function makeRig(level, bp, x = 0, groundY = 0, playerIndex = 0) {
  const sim = new PO.Sim({ gravity: PO.LEVELS[level].gravity });
  const lv = PO.LEVELS[level].create(sim);
  const rig = new PO.Rig(sim, bp, { playerIndex, color: PO.PLAYER_COLORS[playerIndex], x, groundY });
  return { sim, lv, rig };
}

function bpWith(parts) {
  const core = BP.createCore();
  parts.forEach(([socket, type, bind]) => {
    const n = BP.createNode(type);
    if (bind) n.bind = bind.slice();
    core.children[socket] = n;
  });
  return core;
}

function finite(rig) {
  return rig.insts.every((i) => {
    const p = i.body.getPosition();
    return Number.isFinite(p.x) && Number.isFinite(p.y);
  });
}

function press(rig, keys) {
  rig.input = { left: false, right: false, up: false, down: false, actions: [0, 1, 2, 3].map((k) => keys.includes(k)) };
}

console.log('── 1. 各零件：靜置與觸發 ──');
PO.PART_ORDER.forEach((type) => {
  const bind = [1, 0, 0, 0];
  const { sim, rig } = makeRig('sandbox', bpWith([[0, type, bind], [4, type, bind], [6, type, bind]]));
  step(sim, 2.5);
  const idleBreaks = rig.breakEvents;
  press(rig, [0]);
  step(sim, 1.5);
  press(rig, []);
  step(sim, 1);
  const p = rig.corePosition();
  check(finite(rig) && idleBreaks === 0, `${PO.PARTS[type].name}：靜置不斷、數值正常（觸發後斷 ${rig.breakEvents} 個，核心位置 ${p.x.toFixed(1)}, ${p.y.toFixed(1)}）`);
});

console.log('── 2. 保底移動與跳躍 ──');
{
  const { sim, rig } = makeRig('sandbox', BP.createCore());
  step(sim, 0.5);
  rig.input = { left: false, right: true, up: false, down: false, actions: [false, false, false, false] };
  step(sim, 1.2);
  check(rig.corePosition().x > 4, `只有核心：按右 1.2 秒前進 ${rig.corePosition().x.toFixed(2)} m`);
  rig.input = { left: false, right: false, up: true, down: false, actions: [false, false, false, false] };
  let maxY = 0;
  step(sim, 0.5, () => { maxY = Math.max(maxY, rig.corePosition().y); });
  check(maxY > 1.6, `跳躍最高點 ${maxY.toFixed(2)} m`);
}
{
  const heavy = bpWith([[0, 'anchor'], [2, 'paddle', [1, 0, 0, 0]], [4, 'anchor'], [6, 'piston', [0, 1, 0, 0]], [5, 'wheel', [1, 0, 0, 0]], [7, 'wheel', [1, 0, 0, 0]]]);
  const { sim, rig } = makeRig('sandbox', heavy);
  step(sim, 1);
  const x0 = rig.corePosition().x;
  rig.input = { left: false, right: true, up: false, down: false, actions: [false, false, false, false] };
  step(sim, 1.5);
  check(rig.corePosition().x - x0 > 2, `重裝機體（${rig.totalMass.toFixed(1)} kg）按右仍能前進 ${(rig.corePosition().x - x0).toFixed(2)} m`);
}

console.log('── 3. 動力輪往右 ──');
{
  const { sim, rig } = makeRig('sandbox', bpWith([[5, 'wheel', [1, 0, 0, 0]], [7, 'wheel', [1, 0, 0, 0]]]));
  step(sim, 0.8);
  const x0 = rig.corePosition().x;
  press(rig, [0]);
  step(sim, 1.5);
  check(rig.corePosition().x - x0 > 3, `輪子綁 Q+：1.5 秒移動 ${(rig.corePosition().x - x0).toFixed(2)} m（正值 = 往右）`);
}

console.log('── 4. 輸送帶方向 ──');
{
  const { sim, rig } = makeRig('bridge', BP.createCore(), 33, 0);
  step(sim, 2);
  check(rig.corePosition().x < 32, `站在反向輸送帶 2 秒後 x = ${rig.corePosition().x.toFixed(2)}（應往左）`);
}

console.log('── 5. 落地不斷肢 ──');
{
  const bp = bpWith([[0, 'arm', [1, 0, 0, 0]], [4, 'arm', [-1, 0, 0, 0]], [6, 'piston', [0, 1, 0, 0]], [2, 'claw', [0, 0, 1, 0]], [5, 'wheel'], [7, 'wheel']]);
  const { sim, rig } = makeRig('sandbox', bp, 0, 3);
  step(sim, 3);
  check(rig.breakEvents === 0, `從 3 m 高掉落：斷 ${rig.breakEvents} 個`);
}

console.log('── 6. 擺錘撞擊（往右開過窄橋第一個擺錘）──');
{
  let total = 0;
  for (let trial = 0; trial < 6; trial++) {
    const bp = bpWith([[0, 'arm'], [2, 'arm'], [4, 'arm'], [1, 'spinner'], [3, 'thruster']]);
    const { sim, lv, rig } = makeRig('bridge', bp, 7 + trial * 0.7, 0);
    lv.start(0);
    rig.input = { left: false, right: true, up: false, down: false, actions: [false, false, false, false] };
    step(sim, 5);
    total += rig.breakEvents;
  }
  check(total > 0, `6 次開過擺錘，共斷 ${total} 個零件（應該要會斷）`);
}

console.log('── 7. 旋轉刀互砍 ──');
{
  const sim = new PO.Sim({});
  PO.LEVELS.sandbox.create(sim);
  const a = new PO.Rig(sim, bpWith([[0, 'spinner', [1, 0, 0, 0]], [4, 'arm'], [2, 'arm']]), { playerIndex: 0, color: '#ff0000', x: -1.6, groundY: 0 });
  const b = new PO.Rig(sim, bpWith([[4, 'spinner', [1, 0, 0, 0]], [0, 'arm'], [2, 'arm']]), { playerIndex: 1, color: '#00ff00', x: 1.6, groundY: 0 });
  step(sim, 0.8);
  press(a, [0]); press(b, [0]);
  a.input.right = true; b.input.left = true;
  step(sim, 4);
  check(finite(a) && finite(b), `兩台互砍 4 秒：A 斷 ${a.breakEvents}、B 斷 ${b.breakEvents}，場上殘骸 ${sim.debris.length} 群`);
}

console.log('── 8. 斷肢後撿零件 ──');
{
  const sim = new PO.Sim({});
  PO.LEVELS.sandbox.create(sim);
  const a = new PO.Rig(sim, bpWith([[0, 'wheel', [1, 0, 0, 0]]]), { playerIndex: 0, color: '#ff0000', x: 0, groundY: 0 });
  const b = new PO.Rig(sim, BP.createCore(), { playerIndex: 1, color: '#00ff00', x: 3, groundY: 0 });
  step(sim, C.breakGraceSeconds + 0.1);
  a.detach(a.insts.find((i) => i.type === 'wheel'));
  check(BP.countParts(a.blueprint) === 0 && sim.debris.length === 1, '斷肢後從藍圖移除，留下 1 群殘骸');
  const res = b.attachFragment(sim.debris[0]);
  step(sim, 1);
  check(res === 'ok' && BP.countParts(b.blueprint) === 1 && b.blueprint.children.some((c) => c && c.free && c.bind.some(Boolean)), `撿起後接到 B 身上並自動綁鍵（結果 ${res}）`);
}

console.log('── 8b. 斷肢不延續到下一項 ──');
{
  const input = new PO.InputManager(null);
  const game = new PO.Game(input);
  game.join(input.devices[0]);
  game.players[0].blueprint = bpWith([[0, 'wheel', [1, 0, 0, 0]], [2, 'arm', [0, 1, 0, 0]]]);
  game.eventOrder = ['ring', 'heist'];
  game.round = 0;
  game.enterEvent('ring');
  const rig = game.states[0].rig;
  step(game.sim, C.breakGraceSeconds + 0.1);
  rig.detach(rig.insts.find((i) => i.type === 'wheel'));
  check(BP.countParts(game.states[0].blueprint) === 1, '這一場的藍圖少了斷掉的動力輪');
  check(BP.countParts(game.players[0].blueprint) === 2, '玩家組好的藍圖不受影響');
  game.round = 1;
  game.enterEvent('heist');
  check(BP.countParts(game.states[0].blueprint) === 2, '下一項從完整藍圖開始');
}

console.log('── 9. 零件上限與質量比 ──');
{
  const chain = BP.createCore();
  let node = chain;
  for (let i = 0; i < 6; i++) {
    const anchor = BP.createNode('anchor');
    node.children[i === 0 ? 0 : 0] = anchor;
    node = anchor;
  }
  const { sim, rig } = makeRig('sandbox', chain);
  const ok = rig.insts.every((i) => !i.parent || i.body.getMass() <= C.massRatioLimit * i.parent.body.getMass() + 1e-6);
  step(sim, 2);
  check(ok && finite(rig), `6 節配重塊長鏈：每節質量 ≤ 父節點 1.5 倍，2 秒後數值正常（斷 ${rig.breakEvents}）`);
}

console.log('── 10. 完整遊戲流程（模擬 2 位玩家亂按）──');
{
  C.durations.build = 3; C.durations.rebuild = 2; C.durations.event = 8; C.durations.vote = 2;
  const input = new PO.InputManager(null);
  const game = new PO.Game(input);
  const tap = (codes) => { codes.forEach((c) => { input.held.add(c); input.justPressed.add(c); }); };
  const release = (codes) => codes.forEach((c) => input.held.delete(c));
  const frame = () => { input.poll(); game.update(1 / 60); };

  tap(['KeyW']); frame(); release(['KeyW']);
  tap(['KeyI']); frame(); release(['KeyI']);
  check(game.players.length === 2, `大廳加入 ${game.players.length} 位玩家`);
  tap(['Enter']); frame(); release(['Enter']);
  check(game.phase === 'build', `按 Enter 進入組裝（目前 ${game.phase}）`);

  const st = game.stations[0];
  frame();
  tap(['KeyW']); frame(); release(['KeyW']);
  tap(['KeyQ']); frame(); release(['KeyQ']);
  frame();
  check(BP.countParts(game.players[0].blueprint) === 1 && game.players[0].blueprint.children[0].bind[0] === 1, `組裝：↑ 選關節臂、Q 放置並綁定（剩 ${game.players[0].budget} 點）`);
  tap(['KeyD']); frame(); release(['KeyD']);
  tap(['KeyW']); frame(); release(['KeyW']);
  tap(['KeyW']); frame(); release(['KeyW']);
  tap(['KeyE']); frame(); release(['KeyE']);
  frame();
  check(BP.countParts(game.players[0].blueprint) === 2, '第二個插槽放了動力輪');
  tap(['KeyS']); frame(); release(['KeyS']);
  check(st.mode === 'test', '↓ 切換到試駕');
  for (let i = 0; i < 60; i++) { input.held.add('KeyQ'); input.held.add('KeyD'); frame(); }
  release(['KeyQ', 'KeyD']);
  tap(['KeyS']); frame(); release(['KeyS']);
  check(st.mode === 'edit' && BP.countParts(game.players[0].blueprint) === 2, '試駕後回組裝，藍圖沒有被試駕影響');

  const keys = ['KeyA', 'KeyD', 'KeyW', 'KeyS', 'KeyQ', 'KeyE', 'KeyR', 'KeyF', 'KeyJ', 'KeyL', 'KeyI', 'KeyK', 'KeyU', 'KeyO', 'KeyP', 'Semicolon'];
  const seen = new Set();
  let frames = 0;
  let error = null;
  try {
    while (game.phase !== 'final' && frames < 60 * 200) {
      if (frames % 20 === 0) {
        input.held.clear();
        keys.forEach((k) => { if (Math.random() < 0.3) { input.held.add(k); input.justPressed.add(k); } });
      }
      frame();
      seen.add(game.phase + (game.sub ? `:${game.sub}` : ''));
      frames++;
    }
  } catch (e) {
    error = e;
  }
  check(!error, `流程中沒有例外${error ? `：${error.stack}` : ''}`);
  check(game.phase === 'final', `走到總結算（經過 ${[...seen].join(' → ')}，共 ${(frames / 60).toFixed(0)} 秒）`);
  check(game.clips.filter(Boolean).length === 2, '最後一局有每位玩家的精彩片段');
  console.log('      總分：', game.standings().map(({ p, total }) => `${p.name}=${total}（競技 ${p.comp} + 人氣 ${p.votes}）`).join('，'));
}

console.log(failures ? `\n${failures} 項失敗` : '\n全部通過');
process.exitCode = failures ? 1 : 0;
