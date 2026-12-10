/*
 * 規格 5.3：20Hz 環狀緩衝區記錄最近 10 秒的剛體姿態；
 * 每位玩家追蹤「撞擊衝量 / 角速度劇變 / 斷肢」最高峰，峰值過 1.5 秒後把前後各 1.5 秒擷取成精彩片段。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const FIELDS = 5;
  const ANGULAR_WEIGHT = 0.6;
  const BREAK_WEIGHT = 8;
  const STATE_NORMAL = 0, STATE_ACTIVE = 1, STATE_DEBRIS = 2;

  class Recorder {
    constructor(sim, playerCount, getRig) {
      this.registry = sim.registry;
      this.n = playerCount;
      this.getRig = getRig;
      this.interval = 1 / C.replay.hz;
      this.nextSample = 0;
      this.maxFrames = Math.round(C.replay.bufferSeconds * C.replay.hz);
      this.frames = [];
      this.best = Array.from({ length: playerCount }, () => ({ score: 0, t: -1, captureAt: Infinity }));
      this.clips = new Array(playerCount).fill(null);
      this.track = Array.from({ length: playerCount }, () => ({ rig: null, angVel: 0, breaks: 0 }));
    }

    tick(sim) {
      if (sim.time + 1e-9 < this.nextSample) return;
      this.nextSample = sim.time + this.interval;
      this.sample(sim);
    }

    sample(sim) {
      const items = [];
      for (let b = sim.world.getBodyList(); b; b = b.getNext()) {
        const ud = b.getUserData();
        if (!ud || !ud.rid) continue;
        const p = b.getPosition();
        const state = ud.debris ? STATE_DEBRIS : ud.inst && ud.inst.active ? STATE_ACTIVE : STATE_NORMAL;
        items.push(ud.rid, p.x, p.y, b.getAngle(), state);
      }
      const cores = [];
      for (let i = 0; i < this.n; i++) {
        const rig = this.getRig(i);
        cores.push(rig && rig.alive ? rig.core.body.getUserData().rid : -1);
      }
      const frame = { t: sim.time, items, cores };
      this.frames.push(frame);
      if (this.frames.length > this.maxFrames) this.frames.shift();
      this.scoreMoments(frame);
      this.processCaptures(sim.time);
    }

    scoreMoments(frame) {
      for (let i = 0; i < this.n; i++) {
        const rig = this.getRig(i);
        const tr = this.track[i];
        if (!rig || !rig.alive) { tr.rig = null; continue; }
        const w = rig.core.body.getAngularVelocity();
        if (tr.rig !== rig) {
          tr.rig = rig; tr.angVel = w; tr.breaks = rig.breakEvents; rig.impactAccum = 0;
          continue;
        }
        const angDelta = Math.abs(w - tr.angVel);
        const impact = rig.impactAccum / rig.totalMass;
        const breaks = rig.breakEvents - tr.breaks;
        tr.angVel = w; tr.breaks = rig.breakEvents; rig.impactAccum = 0;
        const score = impact + angDelta * ANGULAR_WEIGHT + breaks * BREAK_WEIGHT;
        const b = this.best[i];
        if (score > b.score) {
          b.score = score;
          b.t = frame.t;
          b.captureAt = frame.t + C.replay.clipHalfSeconds;
        }
      }
    }

    processCaptures(now) {
      this.best.forEach((b, i) => {
        if (b.captureAt <= now) {
          this.capture(i);
          b.captureAt = Infinity;
        }
      });
    }

    capture(i) {
      const b = this.best[i];
      const half = C.replay.clipHalfSeconds;
      const frames = this.frames.filter((f) => f.t >= b.t - half && f.t <= b.t + half);
      if (frames.length >= 2) this.clips[i] = { frames, peakT: b.t, score: b.score, player: i };
    }

    finalize() {
      this.best.forEach((b, i) => { if (b.captureAt !== Infinity) this.capture(i); });
      const last = this.frames.length ? this.frames[this.frames.length - 1].t : 0;
      const tail = this.frames.filter((f) => f.t >= last - C.replay.clipHalfSeconds * 2);
      for (let i = 0; i < this.n; i++) {
        if (!this.clips[i] && tail.length >= 2) this.clips[i] = { frames: tail, peakT: last, score: 0, player: i };
      }
      return this.clips;
    }
  }

  /** 播放：以 0.5x 慢動作循環，前後兩格之間做內插。 */
  const Playback = {
    duration(clip) {
      return clip.frames[clip.frames.length - 1].t - clip.frames[0].t;
    },

    index(frame) {
      if (!frame._index) {
        frame._index = new Map();
        for (let k = 0; k < frame.items.length; k += FIELDS) frame._index.set(frame.items[k], k);
      }
      return frame._index;
    },

    sampleAt(clip, elapsedReal) {
      const dur = Playback.duration(clip);
      const t = clip.frames[0].t + ((elapsedReal * C.replay.slowmo) % Math.max(dur, 1e-3));
      const f = clip.frames;
      let k = 0;
      while (k < f.length - 2 && f[k + 1].t <= t) k++;
      const a = f[k], b = f[k + 1];
      const alpha = PO.util.clamp((t - a.t) / Math.max(1e-6, b.t - a.t), 0, 1);
      return { a, b, alpha, t };
    },

    /** 回傳內插後的剛體清單 [{rid, x, y, angle, state}] 與追蹤目標的核心位置。 */
    bodiesAt(clip, elapsedReal) {
      const { a, b, alpha } = Playback.sampleAt(clip, elapsedReal);
      const nextIndex = Playback.index(b);
      const out = [];
      for (let k = 0; k < a.items.length; k += FIELDS) {
        const rid = a.items[k];
        let x = a.items[k + 1], y = a.items[k + 2], ang = a.items[k + 3];
        const j = nextIndex.get(rid);
        if (j !== undefined) {
          x += (b.items[j + 1] - x) * alpha;
          y += (b.items[j + 2] - y) * alpha;
          ang += PO.util.normAngle(b.items[j + 3] - ang) * alpha;
        }
        out.push({ rid, x, y, angle: ang, state: a.items[k + 4] });
      }
      const coreRid = a.cores[clip.player];
      const focus = out.find((o) => o.rid === coreRid) || null;
      return { bodies: out, focus };
    },
  };

  PO.Recorder = Recorder;
  PO.Playback = Playback;
  PO.REPLAY_STATE = { NORMAL: STATE_NORMAL, ACTIVE: STATE_ACTIVE, DEBRIS: STATE_DEBRIS };
})();
