/*
 * Canvas 繪圖：世界座標 y 軸朝上，以 view（視窗 + 鏡頭）轉換。
 * 即時畫面與重播共用同一套形狀繪製，重播只缺少依賴即時狀態的細節（支架、按鍵徽章）。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const U = PO.util;
  const TAU = Math.PI * 2;
  const STRESS_VISIBLE_FROM = 0.35;
  const PAL = {
    ground: '#59647f', groundStroke: '#3a4259',
    hazard: '#e2574c', hazardStroke: '#972b24',
    ball: '#ffd23f', ballStroke: '#b8860b',
    dummy: '#d4a373', dummyStroke: '#8a6440',
    debris: '#aab0bd', debrisStroke: '#6b7180',
    stress: '#ff2020',
    white: '#ffffff',
  };
  const THEMES = {
    sandbox: ['#2c3548', '#4a5875'],
    bridge: ['#6ec3ff', '#d9f2ff'],
    ring: ['#ff9a6b', '#ffe0a8'],
    heist: ['#3b2a6b', '#7a5fb8'],
    replay: ['#1e2433', '#343e57'],
  };

  const R = {
    ctx: null, canvas: null, dpr: 1, w: 0, h: 0, PAL, THEMES,

    init(canvas) {
      this.canvas = canvas;
      this.ctx = canvas.getContext('2d');
      this.resize();
    },

    resize() {
      this.dpr = window.devicePixelRatio || 1;
      this.w = window.innerWidth;
      this.h = window.innerHeight;
      this.canvas.width = Math.round(this.w * this.dpr);
      this.canvas.height = Math.round(this.h * this.dpr);
      this.canvas.style.width = `${this.w}px`;
      this.canvas.style.height = `${this.h}px`;
    },

    screen() {
      this.ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    },

    view(vp, cam) {
      const s = cam.scale;
      return {
        vp, cam, s,
        toScreen: (x, y) => [vp.x + vp.w / 2 + (x - cam.x) * s, vp.y + vp.h / 2 - (y - cam.y) * s],
        contains(x, y, margin = 0) {
          const [sx, sy] = this.toScreen(x, y);
          return sx >= vp.x - margin && sx <= vp.x + vp.w + margin && sy >= vp.y - margin && sy <= vp.y + vp.h + margin;
        },
      };
    },

    beginWorld(view, theme) {
      const { ctx, dpr } = this;
      const { vp, cam, s } = view;
      ctx.save();
      this.screen();
      ctx.beginPath();
      ctx.rect(vp.x, vp.y, vp.w, vp.h);
      ctx.clip();
      const colors = THEMES[theme] || THEMES.sandbox;
      const g = ctx.createLinearGradient(0, vp.y, 0, vp.y + vp.h);
      g.addColorStop(0, colors[0]);
      g.addColorStop(1, colors[1]);
      ctx.fillStyle = g;
      ctx.fillRect(vp.x, vp.y, vp.w, vp.h);
      ctx.setTransform(dpr * s, 0, 0, -dpr * s, dpr * (vp.x + vp.w / 2 - cam.x * s), dpr * (vp.y + vp.h / 2 + cam.y * s));
      if (theme === 'sandbox') this.grid(view);
    },

    endWorld() {
      this.ctx.restore();
    },

    grid(view) {
      const { ctx } = this;
      const { vp, cam, s } = view;
      const halfW = vp.w / 2 / s, halfH = vp.h / 2 / s;
      ctx.strokeStyle = 'rgba(255,255,255,0.06)';
      ctx.lineWidth = 1 / s;
      ctx.beginPath();
      for (let x = Math.floor(cam.x - halfW); x <= cam.x + halfW; x++) { ctx.moveTo(x, cam.y - halfH); ctx.lineTo(x, cam.y + halfH); }
      for (let y = Math.floor(cam.y - halfH); y <= cam.y + halfH; y++) { ctx.moveTo(cam.x - halfW, y); ctx.lineTo(cam.x + halfW, y); }
      ctx.stroke();
    },

    shapePath(s) {
      const { ctx } = this;
      ctx.beginPath();
      if (s.circle) {
        ctx.arc(s.circle[0], s.circle[1], s.circle[2], 0, TAU);
      } else {
        s.poly.forEach(([x, y], i) => (i ? ctx.lineTo(x, y) : ctx.moveTo(x, y)));
        ctx.closePath();
      }
    },

    /** style: { fill, stroke, alpha, glow, partType, active } */
    drawShapes(shapes, x, y, angle, style, view) {
      const { ctx } = this;
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(angle);
      ctx.globalAlpha = style.alpha ?? 1;
      if (style.glow) {
        ctx.shadowColor = style.glow;
        ctx.shadowBlur = 18 * this.dpr;
      }
      ctx.lineWidth = 2.2 / view.s;
      ctx.lineJoin = 'round';
      shapes.forEach((s) => {
        this.shapePath(s);
        ctx.fillStyle = style.fill;
        ctx.fill();
        ctx.strokeStyle = style.glow || style.stroke;
        ctx.stroke();
      });
      ctx.shadowBlur = 0;
      if (style.partType) this.partDecor(style.partType, style.active, view);
      ctx.restore();
    },

    partDecor(type, active, view) {
      const { ctx } = this;
      const lw = 2 / view.s;
      switch (type) {
        case 'core': {
          [-0.17, 0.17].forEach((ex) => {
            ctx.beginPath(); ctx.arc(ex, 0.1, 0.14, 0, TAU); ctx.fillStyle = '#fff'; ctx.fill();
            ctx.beginPath(); ctx.arc(ex + 0.03, 0.08, 0.07, 0, TAU); ctx.fillStyle = '#1b1f2a'; ctx.fill();
          });
          ctx.beginPath(); ctx.arc(0, -0.12, 0.12, Math.PI * 1.15, Math.PI * 1.85, false);
          ctx.strokeStyle = '#1b1f2a'; ctx.lineWidth = lw * 1.2; ctx.stroke();
          break;
        }
        case 'wheel':
          ctx.beginPath(); ctx.moveTo(-0.36, 0); ctx.lineTo(0.36, 0); ctx.moveTo(0, -0.36); ctx.lineTo(0, 0.36);
          ctx.strokeStyle = 'rgba(0,0,0,0.35)'; ctx.lineWidth = lw * 1.5; ctx.stroke();
          ctx.beginPath(); ctx.arc(0, 0, 0.1, 0, TAU); ctx.fillStyle = '#2a2f3d'; ctx.fill();
          break;
        case 'spinner':
          ctx.beginPath(); ctx.arc(0, 0, 0.1, 0, TAU); ctx.fillStyle = '#2a2f3d'; ctx.fill();
          break;
        case 'thruster':
          ctx.beginPath();
          ctx.moveTo(0.44, -0.11); ctx.lineTo(0.6, -0.19); ctx.lineTo(0.6, 0.19); ctx.lineTo(0.44, 0.11); ctx.closePath();
          ctx.fillStyle = '#3a3f4d'; ctx.fill();
          if (active) {
            const len = 0.55 + Math.random() * 0.35;
            ctx.beginPath(); ctx.moveTo(0.6, -0.17); ctx.lineTo(0.6 + len, 0); ctx.lineTo(0.6, 0.17); ctx.closePath();
            ctx.fillStyle = '#ff8a1f'; ctx.fill();
            ctx.beginPath(); ctx.moveTo(0.6, -0.09); ctx.lineTo(0.6 + len * 0.55, 0); ctx.lineTo(0.6, 0.09); ctx.closePath();
            ctx.fillStyle = '#fff36b'; ctx.fill();
          }
          break;
        case 'claw':
          if (active) {
            ctx.fillStyle = '#2a2f3d';
            ctx.fillRect(0.58, -0.26, 0.08, 0.52);
          }
          break;
        case 'anchor':
          ctx.fillStyle = 'rgba(0,0,0,0.25)';
          ctx.fillRect(0.14, -0.18, 0.36, 0.36);
          break;
        default:
          break;
      }
    },

    styleForBody(ud, desc) {
      switch (ud.kind) {
        case 'hazard': return { fill: PAL.hazard, stroke: PAL.hazardStroke };
        case 'ball': return { fill: PAL.ball, stroke: PAL.ballStroke };
        case 'dummy': return { fill: PAL.dummy, stroke: PAL.dummyStroke };
        case 'part': return this.livePartStyle(ud, desc);
        default: return { fill: PAL.ground, stroke: PAL.groundStroke };
      }
    },

    livePartStyle(ud) {
      const inst = ud.inst;
      const base = { partType: ud.partType, active: inst.active };
      if (inst.ghost === 'remove') return { ...base, fill: 'rgba(255,60,60,0.35)', stroke: '#ff3b3b', alpha: 0.9 };
      if (inst.ghost) return { ...base, fill: ud.color, stroke: '#ffffff', alpha: 0.5 };
      if (ud.debris) return { ...base, fill: PAL.debris, stroke: PAL.debrisStroke };
      const stress = U.clamp((inst.stress - STRESS_VISIBLE_FROM) / (1 - STRESS_VISIBLE_FROM), 0, 1);
      return {
        ...base,
        fill: stress > 0 ? U.mixHex(ud.color, PAL.stress, stress) : ud.color,
        stroke: U.shade(ud.color, -0.5),
        glow: inst.active ? R.glowColor(inst) : null,
      };
    },

    glowColor(inst) {
      const rig = inst.rig;
      if (rig) {
        for (let k = 0; k < PO.ACTION_COUNT; k++) {
          if (inst.node.bind[k] && rig.input.actions[k]) return PO.KEY_COLORS[k];
        }
      }
      return PAL.white;
    },

    layerOf(ud) {
      if (ud.kind === 'part') return ud.debris ? 1 : 2;
      if (ud.kind === 'ball') return 3;
      return 0;
    },

    drawLiveWorld(sim, view, opts = {}) {
      const layers = [[], [], [], []];
      for (let b = sim.world.getBodyList(); b; b = b.getNext()) {
        const ud = b.getUserData();
        if (!ud || !ud.rid) continue;
        layers[this.layerOf(ud)].push(b);
      }
      if (opts.level) this.drawDecor(opts.level, view, sim.time, 'back');
      this.drawStruts(sim, view);
      layers.forEach((bodies) => bodies.forEach((b) => {
        const ud = b.getUserData();
        const desc = sim.registry.get(ud.rid);
        if (!desc) return;
        const p = b.getPosition();
        this.drawShapes(desc.shapes, p.x, p.y, b.getAngle(), this.styleForBody(ud, desc), view);
        if (ud.kind === 'ball') this.crown(p.x, p.y, view);
      }));
      if (opts.level) this.drawDecor(opts.level, view, sim.time, 'front');
    },

    drawReplayWorld(registry, bodies, view) {
      const RS = PO.REPLAY_STATE;
      const sorted = bodies.map((o) => ({ o, desc: registry.get(o.rid) })).filter((e) => e.desc);
      const layer = (e) => (e.desc.kind === 'part' ? (e.o.state === RS.DEBRIS ? 1 : 2) : e.desc.kind === 'ball' ? 3 : 0);
      sorted.sort((a, b) => layer(a) - layer(b));
      sorted.forEach(({ o, desc }) => {
        let style;
        if (desc.kind === 'part') {
          style = o.state === RS.DEBRIS
            ? { fill: PAL.debris, stroke: PAL.debrisStroke, partType: desc.partType }
            : { fill: desc.color, stroke: U.shade(desc.color, -0.5), partType: desc.partType, active: o.state === RS.ACTIVE, glow: o.state === RS.ACTIVE ? PAL.white : null };
        } else {
          style = this.styleForBody({ kind: desc.kind }, desc);
        }
        this.drawShapes(desc.shapes, o.x, o.y, o.angle, style, view);
        if (desc.kind === 'ball') this.crown(o.x, o.y, view);
      });
    },

    crown(x, y, view) {
      const { ctx } = this;
      ctx.save();
      ctx.translate(x, y);
      ctx.beginPath();
      ctx.moveTo(-0.42, -0.2); ctx.lineTo(-0.42, 0.25); ctx.lineTo(-0.2, 0.05); ctx.lineTo(0, 0.32);
      ctx.lineTo(0.2, 0.05); ctx.lineTo(0.42, 0.25); ctx.lineTo(0.42, -0.2); ctx.closePath();
      ctx.fillStyle = '#fff7c2';
      ctx.fill();
      ctx.lineWidth = 2 / view.s;
      ctx.strokeStyle = '#b8860b';
      ctx.stroke();
      ctx.restore();
    },

    /** 只有即時畫面畫得出來：輪子/旋轉刀的支架、活塞的套筒。 */
    drawStruts(sim, view) {
      const { ctx } = this;
      sim.rigs.forEach((rig) => rig.insts.forEach((inst) => {
        if (!inst.parent || !(inst.def.offset > 0 || inst.def.joint === 'prismatic')) return;
        const sock = inst.parent.def.sockets[inst.socket];
        const a = inst.parent.body.getWorldPoint(globalThis.planck.Vec2(sock.x, sock.y));
        const b = inst.body.getPosition();
        ctx.beginPath();
        ctx.moveTo(a.x, a.y);
        ctx.lineTo(b.x, b.y);
        ctx.lineCap = 'round';
        ctx.lineWidth = inst.def.joint === 'prismatic' ? 0.24 : 0.16;
        ctx.globalAlpha = inst.ghost ? 0.5 : 1;
        ctx.strokeStyle = inst.def.joint === 'prismatic' ? '#3a3f4d' : U.shade(rig.color, -0.35);
        ctx.stroke();
        ctx.globalAlpha = 1;
      }));
    },

    drawDecor(level, view, time, pass) {
      const { ctx } = this;
      level.decor.forEach((d) => {
        if (pass === 'back') {
          if (d.type === 'flag') this.flag(d, view);
          if (d.type === 'finish') this.finishLine(d, view);
          if (d.type === 'pivot') {
            ctx.fillStyle = '#3a3f4d';
            ctx.fillRect(d.x - 0.5, d.y - 0.15, 1, 0.3);
          }
          if (d.type === 'goal') this.goal(d, view);
        } else {
          if (d.type === 'conveyor') this.conveyor(d, view, time);
          if (d.type === 'hub') {
            ctx.beginPath(); ctx.arc(d.x, d.y, 0.45, 0, TAU); ctx.fillStyle = '#3a3f4d'; ctx.fill();
            ctx.beginPath(); ctx.arc(d.x, d.y, 0.15, 0, TAU); ctx.fillStyle = '#c9ced9'; ctx.fill();
          }
        }
      });
    },

    flag(d, view) {
      const { ctx } = this;
      ctx.strokeStyle = '#e8ecf3';
      ctx.lineWidth = 0.08;
      ctx.beginPath(); ctx.moveTo(d.x, d.y); ctx.lineTo(d.x, d.y + 2.6); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(d.x, d.y + 2.6); ctx.lineTo(d.x + 1, d.y + 2.3); ctx.lineTo(d.x, d.y + 2); ctx.closePath();
      ctx.fillStyle = '#2fcf6a'; ctx.fill();
      const [sx, sy] = view.toScreen(d.x + 0.1, d.y + 2.9);
      this.worldText(d.label, sx, sy, { size: 11, color: '#ffffff', align: 'left' });
    },

    finishLine(d, view) {
      const { ctx } = this;
      const cell = 0.35;
      for (let i = 0; i < 14; i++) {
        for (let j = 0; j < 2; j++) {
          ctx.fillStyle = (i + j) % 2 ? '#111' : '#fff';
          ctx.fillRect(d.x + j * cell, d.y + i * cell, cell, cell);
        }
      }
      const [sx, sy] = view.toScreen(d.x + cell, d.y + 14 * cell + 0.3);
      this.worldText('終點', sx, sy, { size: 14, color: '#ffffff' });
    },

    goal(d, view) {
      const { ctx } = this;
      const x0 = Math.min(d.x0, d.x1), x1 = Math.max(d.x0, d.x1);
      ctx.fillStyle = 'rgba(255,255,255,0.12)';
      ctx.fillRect(x0, d.y0, x1 - x0, d.y1 - d.y0);
      ctx.strokeStyle = 'rgba(255,255,255,0.35)';
      ctx.lineWidth = 0.04;
      ctx.beginPath();
      for (let x = x0; x <= x1; x += 0.5) { ctx.moveTo(x, d.y0); ctx.lineTo(x, d.y1); }
      for (let y = d.y0; y <= d.y1; y += 0.5) { ctx.moveTo(x0, y); ctx.lineTo(x1, y); }
      ctx.stroke();
      const [sx, sy] = view.toScreen((x0 + x1) / 2, d.y1 + 0.6);
      this.worldText('球門', sx, sy, { size: 13, color: '#ffffff' });
    },

    conveyor(d, view, time) {
      const { ctx } = this;
      const spacing = 0.8;
      const offset = ((time * d.speed) % spacing + spacing) % spacing;
      ctx.strokeStyle = 'rgba(255,230,120,0.8)';
      ctx.lineWidth = 0.07;
      ctx.beginPath();
      const dir = Math.sign(d.speed);
      for (let x = d.x0 + offset; x < d.x1; x += spacing) {
        ctx.moveTo(x - 0.15 * dir, d.y - 0.08);
        ctx.lineTo(x + 0.1 * dir, d.y - 0.2);
        ctx.lineTo(x - 0.15 * dir, d.y - 0.32);
      }
      ctx.stroke();
    },

    worldText(str, sx, sy, opts) {
      const { ctx } = this;
      ctx.save();
      this.screen();
      this.text(str, sx, sy, opts);
      ctx.restore();
    },

    text(str, x, y, { size = 16, color = '#fff', align = 'center', baseline = 'middle', weight = 'bold', outline = true } = {}) {
      const { ctx } = this;
      ctx.font = `${weight} ${size}px ${PO.FONT}`;
      ctx.textAlign = align;
      ctx.textBaseline = baseline;
      if (outline) {
        ctx.lineWidth = Math.max(2, size / 5);
        ctx.strokeStyle = 'rgba(10,12,20,0.85)';
        ctx.lineJoin = 'round';
        ctx.strokeText(str, x, y);
      }
      ctx.fillStyle = color;
      ctx.fillText(str, x, y);
    },

    roundRect(x, y, w, h, r) {
      const { ctx } = this;
      ctx.beginPath();
      ctx.moveTo(x + r, y);
      ctx.arcTo(x + w, y, x + w, y + h, r);
      ctx.arcTo(x + w, y + h, x, y + h, r);
      ctx.arcTo(x, y + h, x, y, r);
      ctx.arcTo(x, y, x + w, y, r);
      ctx.closePath();
    },

    /** 規格 3.3：每個零件上的按鍵色塊（Key Badge），按下時放大發亮。 */
    drawBadges(rig, view, labels, size) {
      const { ctx } = this;
      ctx.save();
      this.screen();
      rig.insts.forEach((inst) => {
        const binds = [];
        inst.node.bind.forEach((b, k) => b && binds.push({ k, b }));
        if (!binds.length) return;
        const c = inst.body.getWorldCenter();
        const [sx, sy] = view.toScreen(c.x, c.y);
        const r = size;
        const total = binds.length * (r * 2 + 2) - 2;
        binds.forEach(({ k, b }, idx) => {
          const pressed = rig.input.actions[k];
          const bx = sx - total / 2 + r + idx * (r * 2 + 2);
          const rr = pressed ? r * 1.35 : r;
          ctx.globalAlpha = inst.ghost ? 0.6 : 1;
          ctx.beginPath();
          ctx.arc(bx, sy, rr, 0, TAU);
          ctx.fillStyle = PO.KEY_COLORS[k];
          ctx.fill();
          ctx.lineWidth = pressed ? 3 : 1.5;
          ctx.strokeStyle = pressed ? '#ffffff' : 'rgba(0,0,0,0.6)';
          ctx.stroke();
          const sign = inst.def.polar ? (b < 0 ? '−' : '+') : '';
          this.text(`${labels[k]}${sign}`, bx, sy + 0.5, { size: Math.round(rr * 1.05), color: '#fff', outline: true });
        });
      });
      ctx.restore();
    },

    drawParticles(particles) {
      const { ctx } = this;
      particles.forEach((p) => {
        ctx.globalAlpha = U.clamp(p.life / p.max, 0, 1);
        ctx.fillStyle = p.color;
        ctx.fillRect(p.x - p.size / 2, p.y - p.size / 2, p.size, p.size);
      });
      ctx.globalAlpha = 1;
    },
  };

  PO.Render = R;
})();
