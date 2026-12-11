/*
 * 所有影響玩法的數值都在這個檔案：物理、斷肢、核心移動、每個零件、每個項目的機關與規則、比賽流程、重播。
 * 試玩時想改手感，只需要改這裡；其他檔案只放結構（零件形狀、插槽、場地佈局）與邏輯。
 *
 * 調整的三種方式：
 *   1. 直接改這個檔案，重新整理網頁。
 *   2. 遊戲中按 F2 開即時調整面板：改常用數值，按「複製改過的數值」貼回這裡。
 *   3. 批次模擬：PO_TUNE="core.maxMoveSpeed=8,parts.wheel.speed=20" node tools/balance-sim.js ffa 120
 *      （路徑同這個物件的結構，見 tools/balance-sim.js 開頭的說明）
 *
 * 單位：長度公尺、時間秒、角度弧度、速度公尺/秒，力與扭力會再乘上機體重量（*PerKg），並以 *Max 封頂。
 * 斷肢門檻 breakDv / hitDv 是「等效速度變化」（衝量 ÷ 質量，m/s），說明見 js/parts.js 開頭。
 */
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
  breakCooldownSeconds: 1,   // 同一台機體兩次斷肢的最短間隔，避免一次重擊連斷好幾個
  stressDecayPerSec: 2,      // 關節壓力條每秒消退多少（1 = 滿條）
  minRestMass: 0.1,          // 計算斷肢門檻時「另一側」的最小質量，避免除以接近 0
  attackImpulseMin: 0.3,     // 兩台機體相撞超過這個衝量才記為「誰打了誰」（擂台的擊落歸屬）
  // 「被打中」的衝量要乘上的倍率，依打到自己的東西分類（對手零件另外乘上它自己的 damage）。
  // 數值來自 tools/balance-sim.js 的批次模擬：原本 1 倍時零件一分鐘內斷掉八、九成，配裝差異被抹平。
  hitScale: {
    rig: 0.35,      // 對手機體的零件
    hazard: 0.12,   // 機關（運動學剛體，質量無限大，所以要大幅打折）
    hazardJoint: 0.6, // 這一步碰到機關時，關節受力的倍率（擺錘把機體推去撞東西時，關節衝量會暴增）
    ball: 0.3,      // 皇冠搶奪的球
    debris: 0.3,    // 別人掉下來的殘骸
    ownDebris: 0,   // 自己剛掉下來的殘骸，避免一斷就連鎖斷
  },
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
    // 超過這個重量，核心能推到的最高速度按 √(speedMassRef / 總重) 下降（推力不變）。
    // 重型機體換到的是推得動、推不走（相撲有利），代價是追不上球、過關慢。
    speedMassRef: 6,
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

  // 精彩片段分數 = 撞擊 + 轉速變化 × angularWeight + 斷肢數 × breakWeight
  replay: { hz: 20, bufferSeconds: 10, clipHalfSeconds: 1.5, slowmo: 0.5, angularWeight: 0.6, breakWeight: 8 },

  events: ['bridge', 'ring', 'heist'],
  placementPoints: [3, 2, 1, 0],

  /* ───────── 零件（形狀與插槽在 js/parts.js） ─────────
   * cost 組裝點數；density、friction 物理材質；breakDv 關節被扯斷的門檻、hitDv 被打斷的門檻（越高越耐打）；
   * damage 用這個零件打人時對方承受的倍率；lever 力臂（越長越容易把自己的關節扯斷）；
   * torquePerKg / forcePerKg 乘上機體總重，再以 torqueMax / forceMax 封頂。 */
  parts: {
    // 關節臂：伺服馬達擺動。limit 角度上限（弧度）、swing 按下時擺到的角度、gain 追角度的力道、holdRatio 放開時的保持力
    arm: { cost: 1, density: 2.5, friction: 0.8, limit: 1.75, swing: 1.4, speed: 9, gain: 10, torquePerKg: 14, torqueMax: 320, holdRatio: 1, breakDv: 16, hitDv: 12, damage: 1.4, lever: 1 },
    // 動力輪：持續轉動。speed 轉速（弧度/秒）、idleRatio 放開時的殘留扭力
    wheel: { cost: 1, density: 1.2, friction: 1.4, speed: 18, torquePerKg: 4, torqueMax: 140, idleRatio: 0.02, breakDv: 16, hitDv: 17, damage: 1, lever: 0.5 },
    // 彈簧活塞：stroke 行程（公尺）、extend/retract 伸出與收回的速度與力
    piston: { cost: 1, density: 3, friction: 0.8, stroke: 0.9, extendSpeed: 14, forcePerKg: 70, forceMax: 1600, retractSpeed: 3, retractForcePerKg: 20, breakDv: 16, hitDv: 18, damage: 2.2, lever: 0.8 },
    // 噴射器：accel 推力加速度、fuel 燃料秒數、regen 每秒回充、lockoutFuel 燒光後要回到多少才能再噴
    thruster: { cost: 2, density: 3, friction: 0.5, accel: 22, thrustMax: 700, fuel: 1.6, regen: 0.7, lockoutFuel: 0.3, breakDv: 15, hitDv: 10, damage: 1, lever: 0.5 },
    // 重型槳：參數同關節臂
    paddle: { cost: 2, density: 2.6, friction: 0.6, limit: 2.3, swing: 2.1, speed: 16, gain: 14, torquePerKg: 26, torqueMax: 700, holdRatio: 0.35, breakDv: 18, hitDv: 22, damage: 2.5, lever: 1.4 },
    // 抓取爪：grabDv 抓住後被扯開的門檻、regrabDelay 被扯開後多久才能再抓
    claw: { cost: 2, density: 3, friction: 1.2, grabDv: 16, regrabDelay: 0.5, breakDv: 15, hitDv: 12, damage: 1, lever: 0.6 },
    // 旋轉刀：參數同動力輪
    spinner: { cost: 2, density: 4, friction: 0.4, speed: 26, torquePerKg: 12, torqueMax: 300, idleRatio: 0.05, breakDv: 18, hitDv: 22, damage: 3, lever: 0.6 },
    // 配重塊：沒有動力，只有重量與耐打度
    anchor: { cost: 1, density: 5, friction: 0.8, breakDv: 22, hitDv: 28, damage: 1.2, lever: 0.6 },
  },

  /* ───────── 各項目的機關與規則（平台佈局在 js/levels.js） ───────── */
  levels: {
    bridge: {
      // 擺錘：x 樞軸位置、pivotY 樞軸高度、length 擺長、amplitude 擺幅（弧度）、period 週期、phase 起始相位
      // 週期 4.2–4.5 秒：慢的機體也有足夠空檔通過，快的機體更從容
      pendulums: [
        { x: 12, pivotY: 7.2, length: 6.4, amplitude: 1.0, period: 4.5, phase: 0 },
        { x: 67, pivotY: 8.5, length: 6.4, amplitude: 1.0, period: 4.2, phase: 0 },
        { x: 74, pivotY: 8.5, length: 6.4, amplitude: 1.0, period: 4.2, phase: Math.PI / 2 },
      ],
      pendulumBobRadius: 0.75,
      pendulumFriction: 0.1,     // 低摩擦：被撞的機體會滑開，不會黏在錘頭上跟著擺
      // 推板：x、y 中心、halfW / halfH 半寬半高、amplitude 來回幅度、period 週期、phase 相位
      pushers: [
        { x: 50, y: 0.62, halfW: 0.5, halfH: 0.55, amplitude: 3.5, period: 2.6, phase: 0 },
        { x: 57, y: 0.62, halfW: 0.5, halfH: 0.55, amplitude: 3, period: 2.2, phase: Math.PI },
      ],
      // 反向輸送帶的表面速度（負數 = 往回送）
      conveyorSpeed: -3,
      finalConveyorSpeed: -3.5,
    },
    ring: {
      lives: 3,
      maxHalf: 11,          // 擂台起始半寬
      minHalf: 4.5,         // 縮到最小的半寬
      shrinkDelay: 12,      // 開賽幾秒後開始縮
      shrinkRate: 0.16,     // 每秒縮多少公尺（半寬）
      hubY: 4.6,            // 旋轉臂中心高度
      sweeperHalfLength: 4.4,
      sweeperHalfThickness: 0.22,
      sweepBaseSpeed: 0.9,  // 旋轉臂角速度 = base + gain × 經過秒數
      sweepSpeedGain: 0.035,
    },
    heist: {
      gravity: 8,           // 低重力
      goalLine: 16.6,       // 球越過這條線（且低於門楣）就進球
      goalTop: 3.6,         // 門楣高度
      ballSpawnY: 8,
      ballRadius: 0.8,
      ballDensity: 0.25,
      ballFriction: 0.5,
      ballRestitution: 0.55,
      ballLinearDamping: 0.1,
      ballAngularDamping: 0.3,
      goalResetSeconds: 1.2,  // 進球後多久把球放回中央
      ballResetKick: 4,       // 放回時隨機的水平速度範圍（±一半）
    },
  },
};

/* ───────── F2 即時調整面板列出的數值 ─────────
 * path 同上面 PO.CONFIG 的結構（陣列用數字，例如 levels.bridge.pendulums.0.period）。
 * 零件與核心的數值立即生效；機關與規則從下一個項目開始生效。想多調一個數值，在這裡加一行即可。 */
PO.TUNING_PANEL = [
  { group: '核心移動', path: 'core.maxMoveSpeed', label: '最高速度', step: 0.5 },
  { group: '核心移動', path: 'core.moveAccel', label: '加速度', step: 1 },
  { group: '核心移動', path: 'core.jumpSpeed', label: '跳躍速度', step: 0.5 },
  { group: '核心移動', path: 'core.speedMassRef', label: '超過幾 kg 開始變慢', step: 0.5 },
  { group: '物理', path: 'gravity', label: '重力（皇冠搶奪另計）', step: 1 },
  { group: '斷肢', path: 'breakCooldownSeconds', label: '兩次斷肢最短間隔', step: 0.1 },
  { group: '斷肢', path: 'hitScale.rig', label: '被對手打中的倍率', step: 0.05 },
  { group: '斷肢', path: 'hitScale.hazard', label: '被機關打中的倍率', step: 0.02 },
  { group: '斷肢', path: 'hitScale.debris', label: '被殘骸打中的倍率', step: 0.05 },
  { group: '零件', path: 'parts.wheel.speed', label: '動力輪轉速', step: 1 },
  { group: '零件', path: 'parts.spinner.speed', label: '旋轉刀轉速', step: 1 },
  { group: '零件', path: 'parts.thruster.fuel', label: '噴射器燃料秒數', step: 0.1 },
  { group: '零件', path: 'parts.paddle.torqueMax', label: '重型槳最大扭力', step: 20 },
  { group: '項目', path: 'levels.bridge.pendulums.0.period', label: '窄橋第一個擺錘週期', step: 0.1 },
  { group: '項目', path: 'levels.ring.shrinkRate', label: '擂台每秒縮小', step: 0.02 },
  { group: '項目', path: 'levels.heist.gravity', label: '皇冠搶奪重力', step: 0.5 },
];

/* 讀寫 PO.CONFIG 的小工具，給 F2 面板與批次模擬（PO_TUNE）共用。 */
PO.tuning = (() => {
  const defaults = JSON.parse(JSON.stringify(PO.CONFIG));
  const walk = (root, path) => {
    const keys = path.split('.');
    const last = keys.pop();
    const parent = keys.reduce((o, k) => (o == null ? o : o[k]), root);
    return { parent, last };
  };
  const get = (path, root = PO.CONFIG) => {
    const { parent, last } = walk(root, path);
    return parent == null ? undefined : parent[last];
  };
  /** 設定一個數值；路徑不存在或原本不是數字時丟出錯誤，避免打錯字卻以為改到了。 */
  const set = (path, value) => {
    const { parent, last } = walk(PO.CONFIG, path);
    if (parent == null || typeof parent[last] !== 'number') throw new Error(`tuning：沒有這個數值 ${path}`);
    parent[last] = value;
    // 零件定義在載入時已經複製一份到 PO.PARTS，這裡同步過去
    const m = path.match(/^parts\.(\w+)\.(\w+)$/);
    if (m && PO.PARTS && PO.PARTS[m[1]]) PO.PARTS[m[1]][m[2]] = value;
  };
  /** 和 tuning.js 原始值不同的數值，[{ path, from, to }]。 */
  const changed = () => {
    const out = [];
    const visit = (cur, def, prefix) => {
      Object.keys(def).forEach((k) => {
        const path = prefix ? `${prefix}.${k}` : String(k);
        if (typeof def[k] === 'number') {
          if (cur[k] !== def[k]) out.push({ path, from: def[k], to: cur[k] });
        } else if (def[k] && typeof def[k] === 'object') {
          visit(cur[k], def[k], path);
        }
      });
    };
    visit(PO.CONFIG, defaults, '');
    return out;
  };
  /** "a.b=1,c=2" 格式（PO_TUNE 環境變數）。 */
  const applyString = (text) => {
    (text || '').split(',').map((kv) => kv.trim()).filter(Boolean).forEach((kv) => {
      const [path, v] = kv.split('=');
      const value = Number(v);
      if (!Number.isFinite(value)) throw new Error(`tuning：${path} 的值不是數字（${v}）`);
      set(path.trim(), value);
    });
  };
  return { get, set, changed, applyString, defaults };
})();
