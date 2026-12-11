/*
 * 場地：沙盒（組裝試駕）、窄橋衝刺、旋轉擂台、皇冠搶奪。
 * 規格的 3D 場地改為 2D 側視版本，保留「高碰撞密度＋讓玩家互相干擾」的核心目標。
 *
 * 場地介面：
 *   spawnPoint(i) / respawnPoint(state) → { x, groundY }
 *   start(time)            比賽正式開始（倒數結束）
 *   updatePlayers(states)  每幀更新進度、終點、得分
 *   onFall(state, attackerIndex, states) → 'respawn' | 'out'
 *   isOver(states) / ranking(states) / hud(state)
 *   decor[]、cameraBox、killY
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const V = (x, y) => globalThis.planck.Vec2(x, y);
  const TAU = Math.PI * 2;
  const PLATFORM_HALF_THICKNESS = 0.35;
  const T = PO.CONFIG.levels; // 各項目的機關與規則數值（js/tuning.js）

  function driveKinematic(body, x, y, angle, dt) {
    const p = body.getPosition();
    body.setLinearVelocity(V((x - p.x) / dt, (y - p.y) / dt));
    body.setAngularVelocity((angle - body.getAngle()) / dt);
  }

  function hazardBody(sim, x, y) {
    const body = sim.world.createBody({ type: 'kinematic', position: V(x, y) });
    body.setUserData({ kind: 'hazard' });
    return body;
  }

  function addHazardBox(body, hw, hh, cx, cy, friction = 0.6, isSensor = false) {
    body.createFixture(globalThis.planck.Box(hw, hh, V(cx, cy), 0), { friction, isSensor, userData: { kind: 'hazard', visual: isSensor } });
  }

  function addHazardCircle(body, r, cx, cy, friction) {
    body.createFixture(globalThis.planck.Circle(V(cx, cy), r), { friction, userData: { kind: 'hazard' } });
  }

  class BaseLevel {
    constructor(sim) {
      this.sim = sim;
      this.t0 = Infinity;
      this.decor = [];
      this.cameraBox = null;
      this.killY = -10;
      sim.preStepHooks.push((time, dt) => this.tick(time, dt));
    }

    clock(time = this.sim.time) {
      return Math.max(0, time - this.t0);
    }

    start(time) { this.t0 = time; }
    tick() {}
    updatePlayers() {}
    onFall() { return 'respawn'; }
    isOver() { return false; }
    ranking(states) { return states.map((s) => s.index); }
    hud() { return ''; }

    platform(x0, x1, top, ud = {}) {
      return this.sim.addStaticBox((x0 + x1) / 2, top - PLATFORM_HALF_THICKNESS, (x1 - x0) / 2, PLATFORM_HALF_THICKNESS, ud);
    }

    wall(x, y0, y1, halfWidth = 0.5) {
      return this.sim.addStaticBox(x, (y0 + y1) / 2, halfWidth, (y1 - y0) / 2);
    }

    pendulum(px, py, length, amplitude, period, phase) {
      const body = hazardBody(this.sim, px, py);
      // 圓形、低摩擦的錘頭：被撞的機體會滑開。平頂方塊會讓機體卡在上面跟著擺、一直下不來。
      // 細桿只是外觀（sensor 不碰撞），否則放射狀的機體會被桿子卡住、掛在上面一起擺。
      addHazardBox(body, 0.1, length / 2, 0, -length / 2, T.bridge.pendulumFriction, true);
      addHazardCircle(body, T.bridge.pendulumBobRadius, 0, -length, T.bridge.pendulumFriction);
      this.sim.register(body);
      this.sim.preStepHooks.push((time, dt) => {
        const t = this.clock(time + dt);
        driveKinematic(body, px, py, amplitude * Math.sin((TAU * t) / period + phase), dt);
      });
      this.decor.push({ type: 'pivot', x: px, y: py });
      (this.pendulums = this.pendulums || []).push({ body, px, py, length });
      return body;
    }

    pusher(cx, cy, hw, hh, amplitude, period, phase) {
      const body = hazardBody(this.sim, cx, cy);
      addHazardBox(body, hw, hh, 0, 0);
      this.sim.register(body);
      this.sim.preStepHooks.push((time, dt) => {
        const t = this.clock(time + dt);
        driveKinematic(body, cx + amplitude * Math.sin((TAU * t) / period + phase), cy, 0, dt);
      });
      return body;
    }
  }

  class SandboxLevel extends BaseLevel {
    constructor(sim) {
      super(sim);
      this.killY = sim.killY = -10;
      this.platform(-14, 14, 0);
      this.wall(-14.5, -0.7, 8);
      this.wall(14.5, -0.7, 8);
      sim.addStaticBox(10.75, 0.6, 3.25, 0.6);
      sim.addStaticPolygon([[-9.5, 0], [-5, 0], [-9.5, 1.6]]);
      const dummy = sim.world.createBody({ type: 'dynamic', position: V(-12, 1) });
      dummy.createFixture(globalThis.planck.Box(0.5, 0.8), { density: 1, friction: 0.7, userData: { kind: 'dummy' } });
      dummy.setUserData({ kind: 'dummy' });
      sim.register(dummy);
      this.t0 = 0;
    }

    spawnPoint() { return { x: 0, groundY: 0 }; }
    respawnPoint() { return { x: 0, groundY: 0 }; }
  }

  class BridgeLevel extends BaseLevel {
    constructor(sim) {
      super(sim);
      this.killY = sim.killY = -10;
      this.finishX = 96;
      this.finishCount = 0;
      this.firstFinishTime = null;
      this.checkpoints = [
        { x: -4, y: 0 }, { x: 26, y: 0 }, { x: 46, y: 0 }, { x: 64.5, y: 1.3 }, { x: 84.5, y: 1.3 },
      ];

      this.wall(-10.5, -0.7, 6);
      const B = T.bridge;
      this.platform(-10, 22, 0);
      this.hazardsOn(-10, 22);

      this.platform(24.5, 28, 0);
      this.platform(28, 39, 0, { conveyor: B.conveyorSpeed });
      this.platform(39, 42, 0);
      this.decor.push({ type: 'conveyor', x0: 28, x1: 39, y: 0, speed: B.conveyorSpeed });

      this.platform(44.5, 62, 0);
      this.hazardsOn(44.5, 62);

      this.platform(62, 80, 1.3);
      this.hazardsOn(62, 80);

      this.platform(82.5, 101, 1.3);
      this.platform(86, 92, 1.4, { conveyor: B.finalConveyorSpeed });
      this.decor.push({ type: 'conveyor', x0: 86, x1: 92, y: 1.4, speed: B.finalConveyorSpeed });
      this.wall(101.5, 0.6, 8);
      const placed = this.hazardCount || 0;
      const wanted = B.pendulums.length + B.pushers.length;
      if (placed !== wanted) console.warn(`窄橋：tuning.js 有 ${wanted} 個機關，只有 ${placed} 個落在有機關的平台段上`);

      // 平台之間的缺口（x 範圍）。只給 AI 與提示用，不影響物理。
      this.gaps = [[22, 24.5], [42, 44.5], [80, 82.5]];

      this.checkpoints.forEach((cp, i) => i > 0 && this.decor.push({ type: 'flag', x: cp.x - 2, y: cp.y, label: `CP${i}` }));
      this.decor.push({ type: 'finish', x: this.finishX, y: 1.3 });
    }

    /**
     * 建立樞軸 / 中心落在 [x0, x1) 的擺錘與推板（數值在 tuning.js）。緊接在該段平台之後呼叫，
     * 讓剛體建立順序固定，同一個種子才會跑出同樣結果。擺錘或推板移到別段平台也會自動跟著。
     */
    hazardsOn(x0, x1) {
      const inside = (h) => h.x >= x0 && h.x < x1;
      this.hazardCount = (this.hazardCount || 0) + [...T.bridge.pendulums, ...T.bridge.pushers].filter(inside).length;
      T.bridge.pendulums.filter(inside).forEach((h) => this.pendulum(h.x, h.pivotY, h.length, h.amplitude, h.period, h.phase));
      T.bridge.pushers.filter(inside).forEach((h) => this.pusher(h.x, h.y, h.halfW, h.halfH, h.amplitude, h.period, h.phase));
    }

    initState(state) {
      state.checkpoint = 0;
      state.progress = this.checkpoints[0].x;
    }

    spawnPoint(i) { return { x: -7 + i * 2.4, groundY: 0 }; }

    respawnPoint(state) {
      const cp = this.checkpoints[state.checkpoint || 0];
      return { x: cp.x + (state.index - 1.5) * 0.9, groundY: cp.y };
    }

    updatePlayers(states) {
      states.forEach((s) => {
        if (!s.rig || !s.rig.alive) return;
        const p = s.rig.corePosition();
        s.progress = Math.max(s.progress, p.x);
        this.checkpoints.forEach((cp, i) => {
          if (i > s.checkpoint && p.x >= cp.x - 2 && p.y > cp.y - 1) s.checkpoint = i;
        });
        if (!s.finished && p.x >= this.finishX) {
          s.finished = true;
          s.finishTime = this.clock();
          s.finishPlace = ++this.finishCount;
          if (this.firstFinishTime === null) this.firstFinishTime = s.finishTime;
          this.sim.effects.push({ type: 'banner', text: `${s.player.name} 抵達終點！第 ${s.finishPlace} 名`, color: s.player.color });
        }
      });
    }

    isOver(states) { return states.every((s) => s.finished); }

    ranking(states) {
      return states.slice().sort((a, b) => {
        if (a.finished !== b.finished) return a.finished ? -1 : 1;
        if (a.finished) return a.finishTime - b.finishTime;
        return b.progress - a.progress;
      }).map((s) => s.index);
    }

    hud(s) {
      if (s.finished) return `🏁 第 ${s.finishPlace} 名`;
      const pct = PO.util.clamp((s.progress - this.checkpoints[0].x) / (this.finishX - this.checkpoints[0].x), 0, 1);
      return `進度 ${Math.round(pct * 100)}%`;
    }
  }

  class RingLevel extends BaseLevel {
    constructor(sim) {
      super(sim);
      this.killY = sim.killY = -8;
      const R = T.ring;
      this.lives = R.lives;
      this.maxHalf = R.maxHalf;
      this.minHalf = R.minHalf;
      this.shrinkDelay = R.shrinkDelay;
      this.shrinkRate = R.shrinkRate;
      this.platformHalf = this.maxHalf;
      this.platformBody = sim.world.createBody({ type: 'static', position: V(0, -0.5) });
      this.platformBody.setUserData({ kind: 'ground' });
      this.rebuildPlatform();

      this.hub = { x: 0, y: R.hubY };
      this.sweepAngle = 0;
      this.sweeper = hazardBody(sim, this.hub.x, this.hub.y);
      addHazardBox(this.sweeper, R.sweeperHalfLength, R.sweeperHalfThickness, 0, 0);
      sim.register(this.sweeper);
      this.decor.push({ type: 'hub', x: this.hub.x, y: this.hub.y });
      this.cameraBox = { minX: -12.5, maxX: 12.5, minY: -3, maxY: 9.5 };
      this.eliminations = 0;
    }

    rebuildPlatform() {
      const body = this.platformBody;
      for (let f = body.getFixtureList(); f; ) {
        const next = f.getNext();
        body.destroyFixture(f);
        f = next;
      }
      body.createFixture(globalThis.planck.Box(this.platformHalf, 0.5), { friction: 0.9, userData: {} });
      this.sim.register(body);
    }

    sweepSpeed(t) { return T.ring.sweepBaseSpeed + T.ring.sweepSpeedGain * t; }

    tick(time, dt) {
      const t = this.clock(time);
      if (this.t0 !== Infinity) this.sweepAngle += this.sweepSpeed(t) * dt;
      driveKinematic(this.sweeper, this.hub.x, this.hub.y, this.sweepAngle, dt);
      const half = Math.max(this.minHalf, this.maxHalf - Math.max(0, t - this.shrinkDelay) * this.shrinkRate);
      if (this.platformHalf - half > 0.25) {
        this.platformHalf = half;
        this.rebuildPlatform();
      }
    }

    initState(state) {
      state.lives = this.lives;
      state.kos = 0;
    }

    spawnPoint(i) { return { x: [-8, 8, -5.5, 5.5][i], groundY: 0 }; }

    respawnPoint(state) {
      const side = state.index % 2 === 0 ? -1 : 1;
      return { x: side * Math.max(2.5, this.platformHalf - 2), groundY: 3 };
    }

    onFall(state, attacker, states) {
      state.lives--;
      if (attacker >= 0) {
        states[attacker].kos++;
        this.sim.effects.push({ type: 'banner', text: `${states[attacker].player.name} 把 ${state.player.name} 打下去了！`, color: states[attacker].player.color });
      }
      if (state.lives > 0) return 'respawn';
      state.eliminatedOrder = ++this.eliminations;
      this.sim.effects.push({ type: 'banner', text: `${state.player.name} 出局`, color: state.player.color });
      return 'out';
    }

    isOver(states) {
      return states.length > 1 && states.filter((s) => !s.eliminated).length <= 1;
    }

    ranking(states) {
      return states.slice().sort((a, b) => {
        if (a.eliminated !== b.eliminated) return a.eliminated ? 1 : -1;
        if (a.eliminated) return b.eliminatedOrder - a.eliminatedOrder;
        if (a.lives !== b.lives) return b.lives - a.lives;
        return b.kos - a.kos;
      }).map((s) => s.index);
    }

    hud(s) {
      if (s.eliminated) return `出局　KO ${s.kos}`;
      return `${'♥'.repeat(Math.max(0, s.lives))}　KO ${s.kos}`;
    }
  }

  class HeistLevel extends BaseLevel {
    constructor(sim) {
      super(sim);
      this.killY = sim.killY = -10;
      const H = T.heist;
      this.goalLine = H.goalLine;
      this.goalTop = H.goalTop;
      this.ballSpawn = { x: 0, y: H.ballSpawnY };
      this.ballResetTimer = 0;

      sim.addStaticBox(0, -0.5, 20, 0.5);
      sim.addStaticBox(0, 14.25, 20, 0.25);
      [-1, 1].forEach((side) => {
        this.wall(side * 16.25, this.goalTop, 14, 0.25);
        this.wall(side * 19.75, 0, 14, 0.25);
        sim.addStaticBox(side * 8, 5, 2.2, 0.2);
        this.decor.push({ type: 'goal', side, x0: side * this.goalLine, x1: side * 19.5, y0: 0, y1: this.goalTop });
      });

      const ball = sim.world.createBody({ type: 'dynamic', position: V(this.ballSpawn.x, this.ballSpawn.y), angularDamping: H.ballAngularDamping, linearDamping: H.ballLinearDamping });
      ball.createFixture(globalThis.planck.Circle(H.ballRadius), { density: H.ballDensity, friction: H.ballFriction, restitution: H.ballRestitution, userData: { kind: 'ball' } });
      ball.setUserData({ kind: 'ball' });
      sim.register(ball);
      this.ball = ball;
      this.cameraBox = { minX: -20, maxX: 20, minY: -1, maxY: 14.6 };
    }

    initState(state) {
      state.goals = 0;
    }

    spawnPoint(i) { return { x: [-10, 10, -5, 5][i], groundY: 0 }; }
    respawnPoint(state) { return this.spawnPoint(state.index); }

    tick(time, dt) {
      if (this.ballResetTimer > 0) {
        this.ballResetTimer -= dt;
        if (this.ballResetTimer <= 0) this.resetBall();
        return;
      }
      const p = this.ball.getPosition();
      if (Math.abs(p.x) > this.goalLine && p.y < this.goalTop) this.scoreGoal();
      else if (p.y < this.killY) this.resetBall();
    }

    scoreGoal() {
      this.ballResetTimer = T.heist.goalResetSeconds;
      this.sim.effects.push({ type: 'goal', scorer: this.sim.ballLastTouch });
    }

    resetBall() {
      this.ball.setTransform(V(this.ballSpawn.x, this.ballSpawn.y), 0);
      this.ball.setLinearVelocity(V((Math.random() - 0.5) * T.heist.ballResetKick, 0));
      this.ball.setAngularVelocity(0);
      this.sim.ballLastTouch = -1;
    }

    /** 進球事件由遊戲層呼叫，因為需要對應到玩家狀態。最後碰球的人得分，不分哪一邊球門。 */
    creditGoal(states, scorer) {
      if (scorer < 0) {
        this.sim.effects.push({ type: 'banner', text: '烏龍球！沒人得分', color: '#ffffff' });
        return;
      }
      states[scorer].goals++;
      this.sim.effects.push({ type: 'banner', text: `${states[scorer].player.name} 進球！`, color: states[scorer].player.color });
    }

    ranking(states) {
      return states.slice().sort((a, b) => b.goals - a.goals).map((s) => s.index);
    }

    hud(s) { return `進球 ${s.goals}`; }
  }

  PO.LEVELS = {
    sandbox: { name: '試駕沙盒', get gravity() { return PO.CONFIG.gravity; }, create: (sim) => new SandboxLevel(sim) },
    bridge: {
      name: '窄橋衝刺', get gravity() { return PO.CONFIG.gravity; },
      intro: '衝向終點！小心擺錘、滑牆與反向輸送帶',
      create: (sim) => new BridgeLevel(sim),
    },
    ring: {
      name: '旋轉擂台', get gravity() { return PO.CONFIG.gravity; },
      intro: '把對手打下擂台！中央旋轉臂會越轉越快，擂台會縮小',
      create: (sim) => new RingLevel(sim),
    },
    heist: {
      name: '皇冠搶奪', get gravity() { return T.heist.gravity; },
      intro: '低重力足球：最後碰到皇冠球的人在它進門時得分',
      create: (sim) => new HeistLevel(sim),
    },
  };
})();
