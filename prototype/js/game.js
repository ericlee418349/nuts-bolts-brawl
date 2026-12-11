/*
 * 遊戲流程（規格 2 的核心循環）：
 * 大廳 → 初始組裝 → [比賽 → 重播投票 → 重組] × 局數 → 總結算
 * 這個檔案只處理邏輯，不碰 DOM；畫面在 ui.js、DOM 介面在 main.js。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const U = PO.util;
  const BANNER_SECONDS = 2.6;
  const MAX_BANNERS = 4;
  const SHAKE_ON_BREAK = 0.3;
  const SHAKE_ON_GOAL = 0.5;
  const SHAKE_DECAY = 7;
  const MAX_PLAYERS = 4;
  const SOLO_REPLAY_PADDING = 0.5;

  class Game {
    constructor(input) {
      this.input = input;
      this.players = [];
      this.phase = 'lobby';
      this.paused = false;
      this.timer = 0;
      this.round = 0;
      this.eventOrder = C.events.slice();
      this.stations = [];
      this.sim = null;
      this.level = null;
      this.eventId = null;
      this.states = [];
      this.sub = null;
      this.particles = [];
      this.banners = [];
      this.shake = 0;
      this.hitstop = 0;
      this.accumulator = 0;
      this.camera = { x: 0, y: 2, scale: 30 };
      this.snapCamera = true;
      this.vote = null;
      this.clips = [];
      this.lastResults = null;
      this.elapsed = 0;
      this.listeners = { phase: [], pause: [] };
    }

    on(name, fn) { this.listeners[name].push(fn); }
    emit(name, arg) { this.listeners[name].forEach((fn) => fn(arg)); }

    setPhase(phase) {
      this.phase = phase;
      this.emit('phase', phase);
    }

    skipPressed() {
      return this.input.pressed(PO.GLOBAL_KEYS.skip) || this.input.anyStart();
    }

    banner(text, color = '#ffffff') {
      this.banners.push({ text, color, t: BANNER_SECONDS });
      while (this.banners.length > MAX_BANNERS) this.banners.shift();
    }

    togglePause() {
      this.paused = !this.paused;
      this.emit('pause', this.paused);
    }

    update(dt) {
      if (this.input.pressed(PO.GLOBAL_KEYS.pause) && this.phase !== 'lobby' && this.phase !== 'final') this.togglePause();
      if (this.paused) return;
      this.elapsed += dt;
      this.shake *= Math.exp(-SHAKE_DECAY * dt);
      this.banners.forEach((b) => { b.t -= dt; });
      this.banners = this.banners.filter((b) => b.t > 0);
      switch (this.phase) {
        case 'lobby': this.updateLobby(); break;
        case 'build': this.updateBuild(dt); break;
        case 'event': this.updateEvent(dt); break;
        case 'vote': this.updateVote(dt); break;
        case 'final': if (this.skipPressed()) this.startMatch(); break;
        default: break;
      }
    }

    /* ───────── 大廳 ───────── */

    reindexPlayers() {
      this.players.forEach((p, i) => {
        p.index = i;
        p.name = PO.PLAYER_NAMES[i];
        p.color = PO.PLAYER_COLORS[i];
      });
    }

    join(device) {
      if (this.players.length >= MAX_PLAYERS) return;
      this.players.push({ device, blueprint: PO.Blueprint.createCore(), budget: 0, comp: 0, votes: 0 });
      this.reindexPlayers();
      PO.sfx.pop();
    }

    leave(player) {
      this.players = this.players.filter((p) => p !== player);
      this.reindexPlayers();
      PO.sfx.clack();
    }

    updateLobby() {
      this.input.devices.forEach((dev) => {
        if (!dev.connected) return;
        const player = this.players.find((p) => p.device === dev);
        if (!player && (dev.edges.up || dev.edges.actions.some(Boolean))) this.join(dev);
        else if (player && dev.edges.down) this.leave(player);
      });
      if (this.skipPressed()) this.startMatch();
    }

    startMatch() {
      if (this.players.length === 0) return false;
      this.eventOrder = C.events.length ? C.events.slice() : ['bridge', 'ring', 'heist'];
      this.players.forEach((p) => {
        p.blueprint = PO.Blueprint.createCore();
        p.budget = C.budget.initial;
        p.comp = 0;
        p.votes = 0;
      });
      this.round = 0;
      this.paused = false;
      this.enterBuild(C.durations.build, true);
      return true;
    }

    toLobby() {
      this.sim = null;
      this.level = null;
      this.stations = [];
      this.paused = false;
      this.emit('pause', false);
      this.setPhase('lobby');
    }

    /* ───────── 組裝 ───────── */

    enterBuild(duration, initial) {
      if (!initial) this.players.forEach((p) => { p.budget += C.budget.perRound; });
      this.sim = null;
      this.level = null;
      this.buildInitial = initial;
      this.stations = this.players.map((p) => new PO.BuildStation(this, p));
      this.timer = duration;
      this.lastWholeSecond = Math.ceil(duration);
      this.banners = [];
      this.setPhase('build');
    }

    updateBuild(dt) {
      this.stations.forEach((s) => s.update(dt));
      this.timer -= dt;
      this.countdownBeep();
      if (this.timer <= 0 || this.skipPressed()) {
        this.stations.forEach((s) => s.destroy());
        this.stations = [];
        this.enterEvent(this.eventOrder[this.round]);
      }
    }

    countdownBeep() {
      const whole = Math.ceil(this.timer);
      if (whole < this.lastWholeSecond) {
        this.lastWholeSecond = whole;
        if (whole > 0 && whole <= 3) PO.sfx.beep(false);
      }
    }

    /* ───────── 比賽 ───────── */

    enterEvent(id) {
      const L = PO.LEVELS[id];
      this.eventId = id;
      this.sim = new PO.Sim({ gravity: L.gravity });
      this.level = L.create(this.sim);
      this.states = this.players.map((player, index) => ({
        player, index, rig: null, respawnTimer: 0,
        // 本場用的藍圖副本：斷掉的零件只在這一場消失（重生後也還是缺），
        // 下一項從玩家組好的完整藍圖重新開始，避免被打爛的機體一路落後。
        blueprint: PO.Blueprint.clone(player.blueprint),
        finished: false, eliminated: false, progress: 0,
        scavenge: { t: 0, cluster: null }, nearCluster: null,
      }));
      this.states.forEach((s) => {
        if (this.level.initState) this.level.initState(s);
        this.spawnRig(s, this.level.spawnPoint(s.index));
      });
      this.recorder = new PO.Recorder(this.sim, this.states.length, (i) => this.states[i].rig);
      this.sim.recorder = this.recorder;
      this.sub = 'countdown';
      this.timer = C.durations.countdown;
      this.lastWholeSecond = Math.ceil(this.timer) + 1;
      this.particles = [];
      this.banners = [];
      this.accumulator = 0;
      this.hitstop = 0;
      this.rushApplied = false;
      this.snapCamera = true;
      this.setPhase('event');
    }

    spawnRig(state, point) {
      state.rig = new PO.Rig(this.sim, state.blueprint, {
        playerIndex: state.index, color: state.player.color, x: point.x, groundY: point.groundY,
      });
    }

    updateEvent(dt) {
      const playing = this.sub === 'play';
      const blank = PO.InputManager.blank();
      this.states.forEach((s) => {
        if (s.rig && s.rig.alive) s.rig.input = playing ? s.player.device.cur : blank;
        this.updateScavenge(s, dt, playing);
      });
      this.stepSim(dt);
      PO.Effects.consume(this.sim.drainEffects(), this.effectHooks());
      PO.Effects.updateParticles(this.particles, dt);
      this.checkFalls(dt);
      if (playing) this.level.updatePlayers(this.states);
      PO.Effects.consume(this.sim.drainEffects(), this.effectHooks());

      switch (this.sub) {
        case 'countdown':
          this.timer -= dt;
          this.countdownBeep();
          if (this.timer <= 0) {
            this.sub = 'play';
            this.timer = C.durations.event;
            this.level.start(this.sim.time);
            PO.sfx.beep(true);
            this.banner('開始！');
          }
          break;
        case 'play':
          this.timer -= dt;
          this.applyFinishRush();
          if (this.timer <= 0 || this.level.isOver(this.states) || this.skipPressed()) {
            this.sub = 'outro';
            this.timer = C.durations.outro;
            this.banner('比賽結束！');
            PO.sfx.fanfare();
          }
          break;
        case 'outro':
          this.timer -= dt;
          if (this.timer <= 0 || this.skipPressed()) this.finishEvent();
          break;
        default:
          break;
      }
    }

    applyFinishRush() {
      if (this.rushApplied || this.level.firstFinishTime == null) return;
      this.rushApplied = true;
      if (this.timer > C.durations.finishRush) {
        this.timer = C.durations.finishRush;
        this.banner(`${C.durations.finishRush} 秒後結束！`, '#ffd23f');
      }
    }

    stepSim(dt) {
      if (this.hitstop > 0) {
        this.hitstop -= dt;
        return;
      }
      const h = 1 / C.physicsHz;
      this.accumulator += dt;
      let steps = 0;
      while (this.accumulator >= h && steps < C.maxStepsPerFrame) {
        this.sim.step(h);
        this.accumulator -= h;
        steps++;
      }
      if (steps >= C.maxStepsPerFrame) this.accumulator = 0;
    }

    effectHooks() {
      return {
        particles: this.particles,
        onBreak: () => {
          this.shake = Math.max(this.shake, SHAKE_ON_BREAK);
          this.hitstop = C.hitstopSeconds;
        },
        onGoal: (fx) => {
          this.level.creditGoal(this.states, fx.scorer);
          PO.sfx.goal();
          this.shake = Math.max(this.shake, SHAKE_ON_GOAL);
          const p = this.level.ball.getPosition();
          PO.Effects.burst(this.particles, p.x, p.y, ['#ffd23f', '#ffffff', '#ff5fa2', '#2fc6ff'], 40, 12, 0.18, 1);
        },
        onBanner: (fx) => this.banner(fx.text, fx.color),
      };
    }

    /** 規格 3.4：在殘骸附近按住「撿」1 秒，接到自己身上。 */
    updateScavenge(state, dt, playing) {
      const sc = state.scavenge;
      const rig = state.rig;
      state.nearCluster = rig && rig.alive ? this.nearestClusterTo(rig) : null;
      if (!playing || !state.nearCluster || !state.player.device.cur.down) {
        sc.t = 0;
        sc.cluster = null;
        return;
      }
      if (sc.cluster !== state.nearCluster) {
        sc.cluster = state.nearCluster;
        sc.t = 0;
      }
      sc.t += dt;
      if (sc.t < C.scavengeHoldSeconds) return;
      const result = rig.attachFragment(sc.cluster);
      sc.t = 0;
      sc.cluster = null;
      if (result === 'full') this.banner(`${state.player.name} 零件已滿 ${C.maxParts} 個`, state.player.color);
      if (result === 'nosocket') this.banner(`${state.player.name} 沒有空插槽了`, state.player.color);
    }

    nearestClusterTo(rig) {
      let best = null, bestD = Infinity;
      rig.insts.forEach((inst) => {
        const p = inst.body.getWorldCenter();
        const cluster = this.sim.findNearestCluster(p, C.scavengeRadius);
        if (!cluster) return;
        const q = cluster.root.body.getWorldCenter();
        const d = (p.x - q.x) ** 2 + (p.y - q.y) ** 2;
        if (d < bestD) { bestD = d; best = cluster; }
      });
      return best;
    }

    checkFalls(dt) {
      this.states.forEach((s) => {
        if (s.rig && s.rig.alive) {
          if (s.rig.corrupt || s.rig.corePosition().y < this.level.killY) this.handleFall(s);
          return;
        }
        if (s.eliminated || s.respawnTimer <= 0) return;
        s.respawnTimer -= dt;
        if (s.respawnTimer <= 0) this.spawnRig(s, this.level.respawnPoint(s));
      });
    }

    handleFall(state) {
      const hit = state.rig.lastHit;
      const attacker = hit && this.sim.time - hit.time < C.lastHitMemorySeconds && hit.by !== state.index ? hit.by : -1;
      state.rig.destroy();
      state.rig = null;
      PO.sfx.fall();
      const result = this.sub === 'play' ? this.level.onFall(state, attacker, this.states) : 'respawn';
      if (result === 'out') state.eliminated = true;
      else state.respawnTimer = C.respawnDelay;
    }

    finishEvent() {
      const order = this.level.ranking(this.states);
      const multi = this.players.length > 1;
      this.lastResults = {
        eventId: this.eventId,
        name: PO.LEVELS[this.eventId].name,
        rows: order.map((idx, place) => {
          const gain = multi ? C.placementPoints[place] ?? 0 : 0;
          this.players[idx].comp += gain;
          return { idx, place, gain, detail: this.level.hud(this.states[idx]) };
        }),
      };
      this.clips = this.recorder.finalize();
      this.replayRegistry = this.sim.registry;
      this.replayLevel = this.level;
      this.sim.recorder = null;
      this.enterVote();
    }

    /* ───────── 重播與投票 ───────── */

    enterVote() {
      const n = this.players.length;
      this.vote = {
        ballots: this.players.map((p, i) => ({ cursor: n > 1 ? (i + 1) % n : -1, choice: -1 })),
        revealed: false, revealTimer: 0, clock: 0, tally: null,
        cams: this.players.map(() => null),
      };
      const longest = Math.max(0, ...this.clips.filter(Boolean).map((c) => PO.Playback.duration(c)));
      this.timer = n > 1 ? C.durations.vote : longest / C.replay.slowmo + SOLO_REPLAY_PADDING;
      this.setPhase('vote');
    }

    updateVote(dt) {
      const v = this.vote;
      v.clock += dt;
      const n = this.players.length;
      if (v.revealed) {
        v.revealTimer -= dt;
        if (v.revealTimer <= 0 || this.skipPressed()) this.afterVote();
        return;
      }
      if (n > 1) this.players.forEach((p, i) => this.updateBallot(p, i, n));
      this.timer -= dt;
      const allVoted = n > 1 && v.ballots.every((b) => b.choice >= 0);
      if (this.timer <= 0 || allVoted || this.skipPressed()) this.revealVotes();
    }

    updateBallot(player, i, n) {
      const b = this.vote.ballots[i];
      if (b.choice >= 0) return;
      const e = player.device.edges;
      if (e.left || e.right) {
        const step = e.right ? 1 : -1;
        do { b.cursor = (b.cursor + step + n) % n; } while (b.cursor === i);
        PO.sfx.tick();
      }
      if (e.up || e.actions.some(Boolean)) {
        b.choice = b.cursor;
        PO.sfx.vote();
      }
    }

    revealVotes() {
      const v = this.vote;
      const n = this.players.length;
      v.revealed = true;
      v.revealTimer = n > 1 ? C.durations.voteReveal : 0;
      v.tally = new Array(n).fill(0);
      v.ballots.forEach((b) => { if (b.choice >= 0) v.tally[b.choice]++; });
      v.tally.forEach((count, i) => { this.players[i].votes += count; });
      if (n > 1) PO.sfx.fanfare();
    }

    afterVote() {
      this.round++;
      this.sim = null;
      if (this.round < this.eventOrder.length) this.enterBuild(C.durations.rebuild, false);
      else this.setPhase('final');
    }

    standings() {
      return this.players
        .map((p) => ({ p, total: p.comp + p.votes }))
        .sort((a, b) => b.total - a.total || b.p.votes - a.p.votes);
    }
  }

  PO.Game = Game;
})();
