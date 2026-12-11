/*
 * 把 balance-sim.js 的 JSONL 輸出整理成規格 3.4 的指標：
 *   node tools/balance-report.js <資料夾> [--json out.json]
 */
const fs = require('fs');
const path = require('path');
const { ARCHETYPES } = require('./balance-sim.js');

const dir = process.argv[2];
const jsonOut = process.argv.indexOf('--json') > 0 ? process.argv[process.argv.indexOf('--json') + 1] : null;
const load = (mode) => fs.readdirSync(dir).filter((f) => f.startsWith(mode + '_') && f.endsWith('.jsonl'))
  .flatMap((f) => fs.readFileSync(path.join(dir, f), 'utf8').split('\n').filter(Boolean).map((l) => JSON.parse(l)));

const EVENTS = ['bridge', 'ring', 'heist'];
const EV_NAME = { bridge: '窄橋衝刺', ring: '旋轉擂台', heist: '皇冠搶奪' };
const POINTS = [3, 2, 1, 0];
const pct = (x) => `${(x * 100).toFixed(0)}%`;
const mean = (a) => (a.length ? a.reduce((s, x) => s + x, 0) / a.length : 0);
const median = (a) => { const b = a.slice().sort((x, y) => x - y); return b.length ? b[Math.floor(b.length / 2)] : 0; };
function wilson(k, n, z = 1.96) {
  if (!n) return [0, 0];
  const p = k / n, d = 1 + z * z / n, c = p + z * z / (2 * n), r = z * Math.sqrt(p * (1 - p) / n + z * z / (4 * n * n));
  return [(c - r) / d, (c + r) / d];
}
function spearman(a, b) {
  const rank = (v) => { const idx = v.map((x, i) => [x, i]).sort((p, q) => q[0] - p[0]); const r = []; idx.forEach(([, i], k) => { r[i] = k; }); return r; };
  const ra = rank(a), rb = rank(b), n = a.length;
  return 1 - 6 * ra.reduce((s, x, i) => s + (x - rb[i]) ** 2, 0) / (n * (n * n - 1));
}
function chiSqP(x, k) {
  // 上尾機率，用 Wilson–Hilferty 近似
  const z = (Math.cbrt(x / k) - (1 - 2 / (9 * k))) / Math.sqrt(2 / (9 * k));
  const t = 1 / (1 + 0.2316419 * Math.abs(z));
  const d = 0.3989423 * Math.exp(-z * z / 2);
  const q = d * t * (0.3193815 + t * (-0.3565638 + t * (1.781478 + t * (-1.821256 + t * 1.330274))));
  return z > 0 ? q : 1 - q;
}
const report = { events: {} };
const lines = [];
const out = (s = '') => lines.push(s);

/* ───────── 原型機體混戰 ───────── */
const ffa = load('ffa');
const archIds = Object.keys(ARCHETYPES);
out(`# 自由度與配裝策略驗證（原型 ${ffa.length} 場原型機體混戰）`);
const winRates = {};
let allBreaks = 0, allPlay = 0;
const stuckAll = [];
EVENTS.forEach((ev) => {
  const ms = ffa.filter((m) => m.ev === ev);
  const rows = archIds.map((a) => {
    const ps = ms.flatMap((m) => m.players.filter((p) => p.arch === a));
    const wins = ps.filter((p) => p.place === 0).length;
    return {
      arch: a, name: ARCHETYPES[a].name, n: ps.length, wins, rate: ps.length ? wins / ps.length : 0, ci: wilson(wins, ps.length),
      pts: mean(ps.map((p) => POINTS[p.place] ?? 0)),
      breaksPerMin: mean(ps.map((p) => (p.playTime > 0 ? p.breaks / p.playTime * 60 : 0))),
      partsLeft: mean(ps.map((p) => (p.start ? p.end / p.start : 1))),
      stuck: median(ps.map((p) => p.stuckFrac)),
      picked: mean(ps.map((p) => p.picked)),
    };
  }).sort((x, y) => y.rate - x.rate);
  const totalWins = rows.reduce((s, r) => s + r.wins, 0);
  const topShare = rows[0].wins / totalWins;
  const viable = rows.filter((r) => r.rate > 0.25).length;
  const sig = rows.filter((r) => r.ci[0] > 0.25).length;
  // 卡方檢定：原型與是否拿第一名無關的虛無假設（自由度 = 原型數 - 1）
  const pAll = totalWins / rows.reduce((t, r) => t + r.n, 0);
  const chi = rows.reduce((t, r) => t + (r.wins - r.n * pAll) ** 2 / (r.n * pAll) + ((r.n - r.wins) - r.n * (1 - pAll)) ** 2 / (r.n * (1 - pAll)), 0);
  const pValue = chiSqP(chi, rows.length - 1);
  ms.forEach((m) => m.players.forEach((p) => { if (p.start) { allBreaks += p.breaks; allPlay += p.playTime; } stuckAll.push(p.stuckFrac); }));
  winRates[ev] = Object.fromEntries(rows.map((r) => [r.arch, r.rate]));
  report.events[ev] = { matches: ms.length, rows, topShare, viable, sigViable: sig, chi, pValue, playTime: mean(ms.map((m) => m.players[0].playTime)) };
  out(`\n## ${EV_NAME[ev]}（${ms.length} 場，平均比賽 ${mean(ms.map((m) => m.players[0].playTime)).toFixed(0)} 秒）`);
  out('| 原型 | 出場 | 第一名率 | 95% 區間 | 平均名次分 | 斷肢/分 | 剩餘零件 | 卡住時間 |');
  rows.forEach((r) => out(`| ${r.name} | ${r.n} | ${pct(r.rate)} | ${pct(r.ci[0])}–${pct(r.ci[1])} | ${r.pts.toFixed(2)} | ${r.breaksPerMin.toFixed(1)} | ${pct(r.partsLeft)} | ${pct(r.stuck)} |`));
  out(`最強原型占勝場 ${pct(topShare)}（目標 ≤40%）；第一名率高於隨機 25% 的原型 ${viable} 種（目標 ≥3），其中信賴區間下限仍高於 25% 的 ${sig} 種。卡方檢定 p = ${pValue.toFixed(3)}（< 0.05 才代表「選哪個原型」真的影響勝率）。`);
});
const top3 = Object.fromEntries(EVENTS.map((ev) => [ev, Object.entries(winRates[ev]).sort((a, b) => b[1] - a[1]).slice(0, 3).map(([a]) => a)]));
const inTop3 = archIds.filter((a) => EVENTS.some((ev) => top3[ev].includes(a)));
const rho = {
  'bridge-ring': spearman(archIds.map((a) => winRates.bridge[a]), archIds.map((a) => winRates.ring[a])),
  'bridge-heist': spearman(archIds.map((a) => winRates.bridge[a]), archIds.map((a) => winRates.heist[a])),
  'ring-heist': spearman(archIds.map((a) => winRates.ring[a]), archIds.map((a) => winRates.heist[a])),
};
report.rotation = { top3, inTop3, total: archIds.length, rho };
report.breakRate = allBreaks / allPlay * 60;
report.stuckMedian = median(stuckAll);
out('\n## 跨項目輪替');
EVENTS.forEach((ev) => out(`- ${EV_NAME[ev]} 前三：${top3[ev].map((a) => ARCHETYPES[a].name).join('、')}`));
out(`- 至少在一個項目進前三的原型：${inTop3.length} / ${archIds.length}（目標 100%）`);
out(`- 項目之間勝率排名的 Spearman 相關：${Object.entries(rho).map(([k, v]) => `${k} ${v.toFixed(2)}`).join('，')}（越低代表不同項目需要不同機體）`);
out(`- 斷肢率（有零件的機體）：每人每分鐘 ${report.breakRate.toFixed(1)} 個（目標 1.0–3.0）；卡住時間中位數 ${pct(report.stuckMedian)}（目標 ≤15%）`);

/* ───────── 技巧差距 ───────── */
const skill = load('skill');
let uWins = 0, pairs = 0;
skill.forEach((m) => {
  const u = m.players.filter((p) => p.bot === 'utility'), k = m.players.filter((p) => p.bot === 'masher');
  u.forEach((a) => k.forEach((b) => { pairs++; if (a.place < b.place) uWins++; }));
});
report.skill = { matches: skill.length, rate: uWins / pairs };
out(`\n## 技巧差距（${skill.length} 場，每場 2 台 Utility 對 2 台 Masher）`);
out(`- Utility 名次贏過 Masher 的比例：${pct(uWins / pairs)}（目標 60–80%）`);
EVENTS.forEach((ev) => {
  let w = 0, n = 0;
  skill.filter((m) => m.ev === ev).forEach((m) => { const u = m.players.filter((p) => p.bot === 'utility'), k = m.players.filter((p) => p.bot === 'masher'); u.forEach((a) => k.forEach((b) => { n++; if (a.place < b.place) w++; })); });
  report.skill[ev] = w / n;
  out(`  - ${EV_NAME[ev]}：${pct(w / n)}`);
});

/* ───────── 隨機藍圖 ───────── */
const rnd = load('random');
const partTypes = ['arm', 'wheel', 'piston', 'thruster', 'paddle', 'claw', 'spinner', 'anchor'];
const PART_NAME = { arm: '關節臂', wheel: '動力輪', piston: '彈簧活塞', thruster: '噴射器', paddle: '重型槳', claw: '抓取爪', spinner: '旋轉刀', anchor: '配重塊' };
report.parts = {};
out(`\n## 隨機藍圖混戰（${rnd.length} 場，隨便拼）`);
out('| 零件 | 項目 | 有裝的平均名次分 | 沒裝的 | 差 |');
EVENTS.forEach((ev) => {
  const ps = rnd.filter((m) => m.ev === ev).flatMap((m) => m.players);
  report.parts[ev] = {};
  partTypes.forEach((t) => {
    const w = ps.filter((p) => p.parts.includes(t)), wo = ps.filter((p) => !p.parts.includes(t));
    const a = mean(w.map((p) => POINTS[p.place] ?? 0)), b = mean(wo.map((p) => POINTS[p.place] ?? 0));
    report.parts[ev][t] = { with: a, without: b, lift: a - b, n: w.length };
  });
  const sorted = Object.entries(report.parts[ev]).sort((x, y) => y[1].lift - x[1].lift);
  sorted.forEach(([t, v]) => out(`| ${PART_NAME[t]} | ${EV_NAME[ev]} | ${v.with.toFixed(2)} | ${v.without.toFixed(2)} | ${v.lift >= 0 ? '+' : ''}${v.lift.toFixed(2)} |`));
});
const winners = rnd.flatMap((m) => m.players.filter((p) => p.place === 0));
const counts = partTypes.map((t) => winners.reduce((s, p) => s + p.parts.filter((x) => x === t).length, 0));
const tot = counts.reduce((s, x) => s + x, 0);
const H = -counts.reduce((s, c) => (c ? s + (c / tot) * Math.log(c / tot) : s), 0) / Math.log(partTypes.length);
const allP = rnd.flatMap((m) => m.players);
const byCount = [0, 1, 2, 3, 4, 5, 6, 7, 8].map((k) => { const g = allP.filter((p) => (k < 8 ? p.parts.length === k : p.parts.length >= 8)); return { k, n: g.length, pts: mean(g.map((p) => POINTS[p.place] ?? 0)) }; }).filter((g) => g.n >= 10);
report.entropy = H;
report.byCount = byCount;
out(`- 勝方零件使用熵（正規化）：${H.toFixed(2)}（目標 ≥0.6）`);
out(`- 零件數與平均名次分：${byCount.map((g) => `${g.k}${g.k === 8 ? '+' : ''} 個 ${g.pts.toFixed(2)}（n=${g.n}）`).join('，')}`);

/* ───────── 單人 ───────── */
const solo = load('solo');
const playable = solo.filter((s) => s.dx10 >= 5).length / solo.length;
const coreFin = solo.filter((s) => s.coreOnly.finished).length / solo.length;
report.solo = { n: solo.length, playable, coreFinish: coreFin, coreProgress: mean(solo.map((s) => s.coreOnly.progress)), dx10Median: median(solo.map((s) => s.dx10)) };
out(`\n## 難易度（單人 ${solo.length} 次）`);
out(`- 亂拼可玩率（隨機藍圖 10 秒內前進 ≥5 公尺）：${pct(playable)}（目標 ≥70%），中位數前進 ${report.solo.dx10Median.toFixed(1)} 公尺`);
out(`- 保底完成率（只有核心跑完窄橋）：${pct(coreFin)}（目標 ≥60%），平均跑到 x = ${report.solo.coreProgress.toFixed(0)}（終點 x = 96）`);

console.log(lines.join('\n'));
if (jsonOut) fs.writeFileSync(jsonOut, JSON.stringify(report, null, 1));
