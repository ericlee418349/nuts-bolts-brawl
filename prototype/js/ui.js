/* 各階段的 Canvas 畫面：組裝分割畫面、比賽 HUD、重播投票。 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const U = PO.util;
  const R = PO.Render;
  const TAU = Math.PI * 2;
  const GAP = 6;
  const TOP_BAR = 46;
  const PANEL_H = 100;
  const CARD_W = 230;
  const CARD_H = 70;
  const DIRECTION_ARROWS = ['→', '↗', '↑', '↖', '←', '↙', '↓', '↘'];
  const KEY_NAMES = { ArrowLeft: '←', ArrowRight: '→', ArrowUp: '↑', ArrowDown: '↓', Semicolon: ';' };

  const keyName = (code) => KEY_NAMES[code] || code.replace(/^Key/, '').replace(/^Numpad/, 'Num');

  function navLabels(device) {
    if (!device.keyboard) return { left: '←', right: '→', up: '↑', down: '↓' };
    const s = device.keyboard;
    return { left: keyName(s.left), right: keyName(s.right), up: keyName(s.up), down: keyName(s.down) };
  }

  function formatTime(t) {
    const s = Math.max(0, Math.ceil(t));
    return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
  }

  function layout(n, area) {
    if (n <= 1) return [area];
    if (n === 2) {
      const w = (area.w - GAP) / 2;
      return [0, 1].map((i) => ({ x: area.x + i * (w + GAP), y: area.y, w, h: area.h }));
    }
    const w = (area.w - GAP) / 2, h = (area.h - GAP) / 2;
    const cells = [0, 1, 2, 3].slice(0, n).map((i) => ({ x: area.x + (i % 2) * (w + GAP), y: area.y + Math.floor(i / 2) * (h + GAP), w, h }));
    // 3 人時第三格佔滿下排，不留一塊黑色的空格
    if (n === 3) cells[2].w = area.w;
    return cells;
  }

  function topBar(title, right, sub) {
    const ctx = R.ctx;
    ctx.fillStyle = 'rgba(12,15,24,0.92)';
    ctx.fillRect(0, 0, R.w, TOP_BAR);
    R.text(title, 16, TOP_BAR / 2, { size: 18, align: 'left' });
    if (sub) R.text(sub, R.w / 2, TOP_BAR / 2, { size: 13, color: '#b9c2d6', outline: false });
    if (right) R.text(right, R.w - 16, TOP_BAR / 2, { size: 22, align: 'right', color: '#ffd23f' });
  }

  function keyBadge(x, y, r, color, label, lit) {
    const ctx = R.ctx;
    ctx.beginPath();
    ctx.arc(x, y, lit ? r * 1.2 : r, 0, TAU);
    ctx.fillStyle = color;
    ctx.fill();
    ctx.lineWidth = lit ? 3 : 1.5;
    ctx.strokeStyle = lit ? '#fff' : 'rgba(0,0,0,0.5)';
    ctx.stroke();
    R.text(label, x, y + 0.5, { size: Math.round(r * 1.1) });
  }

  const UI = {
    draw(game, dt) {
      const ctx = R.ctx;
      R.screen();
      ctx.clearRect(0, 0, R.w, R.h);
      switch (game.phase) {
        case 'build': UI.drawBuild(game, dt); break;
        case 'event': UI.drawEvent(game, dt); break;
        case 'vote': UI.drawVote(game, dt); break;
        default: UI.drawBackdrop(game); break;
      }
      UI.drawBanners(game);
    },

    drawBackdrop(game) {
      const ctx = R.ctx;
      const g = ctx.createLinearGradient(0, 0, 0, R.h);
      g.addColorStop(0, '#1b2236');
      g.addColorStop(1, '#3a2f5c');
      ctx.fillStyle = g;
      ctx.fillRect(0, 0, R.w, R.h);
      const t = game.elapsed;
      for (let i = 0; i < 24; i++) {
        const x = (i * 157 + t * (20 + i * 3)) % (R.w + 80) - 40;
        const y = (i * 97) % R.h;
        ctx.globalAlpha = 0.12;
        ctx.fillStyle = PO.PLAYER_COLORS[i % 4];
        ctx.beginPath();
        ctx.arc(x, y, 18 + (i % 5) * 6, 0, TAU);
        ctx.fill();
      }
      ctx.globalAlpha = 1;
    },

    /* ───────── 組裝 ───────── */

    drawBuild(game, dt) {
      const next = PO.LEVELS[game.eventOrder[game.round]];
      const title = game.buildInitial ? '🔧 組裝階段' : `🔁 重組階段（第 ${game.round + 1} 局）`;
      topBar(title, formatTime(game.timer), `下一項：${next.name}　｜　Enter 提前開始　Esc 暫停`);
      const area = { x: 0, y: TOP_BAR + GAP, w: R.w, h: R.h - TOP_BAR - GAP };
      layout(game.stations.length, area).forEach((vp, i) => UI.drawStation(game.stations[i], vp, dt));
    },

    drawStation(st, vp, dt) {
      const ctx = R.ctx;
      const p = st.player;
      const worldVp = { x: vp.x, y: vp.y, w: vp.w, h: vp.h - PANEL_H };
      st.updateCamera(worldVp, dt);
      const view = R.view(worldVp, st.camera);
      R.beginWorld(view, 'sandbox');
      R.drawLiveWorld(st.sim, view, { level: st.level });
      if (st.mode === 'edit') UI.drawSlotMarker(st, view, uiClock());
      R.drawParticles(st.particles);
      R.endWorld();
      R.drawBadges(st.rig, view, p.device.labels, st.mode === 'edit' ? 10 : 8);

      ctx.strokeStyle = p.color;
      ctx.lineWidth = 3;
      ctx.strokeRect(vp.x + 1.5, vp.y + 1.5, vp.w - 3, vp.h - 3);
      const modeLabel = st.mode === 'edit' ? '🔧 組裝' : '🚗 試駕（零件可能撞斷，回組裝即復原）';
      R.text(`${p.name}　${p.device.name}　${modeLabel}`, vp.x + 12, vp.y + 18, { size: 15, align: 'left', color: p.color });
      const parts = PO.Blueprint.countParts(p.blueprint);
      const budget = C.budget.unlimited ? '∞' : p.budget;
      R.text(`點數 ${budget}　零件 ${parts}/${C.maxParts}`, vp.x + vp.w - 12, vp.y + 18, { size: 15, align: 'right' });

      UI.drawPalette(st, { x: vp.x, y: vp.y + vp.h - PANEL_H, w: vp.w, h: PANEL_H });

      if (st.messageTimer > 0 && st.message) {
        R.text(st.message.text, vp.x + vp.w / 2, vp.y + 50, {
          size: 22, color: st.message.isError ? '#ff6b6b' : '#ffffff',
        });
      }
    },

    drawSlotMarker(st, view, time) {
      const m = st.slotMarker();
      if (!m) return;
      const ctx = R.ctx;
      const pulse = 0.18 + 0.05 * Math.sin(time * 8);
      ctx.beginPath();
      ctx.arc(m.x, m.y, m.occupied ? pulse + 0.1 : pulse, 0, TAU);
      ctx.lineWidth = 3 / view.s;
      ctx.strokeStyle = '#ffd23f';
      ctx.stroke();
      const len = 0.7;
      const ex = m.x + Math.cos(m.angle) * len, ey = m.y + Math.sin(m.angle) * len;
      ctx.beginPath();
      ctx.moveTo(m.x, m.y);
      ctx.lineTo(ex, ey);
      ctx.stroke();
      const head = 0.18;
      ctx.beginPath();
      ctx.moveTo(ex, ey);
      ctx.lineTo(ex - Math.cos(m.angle - 0.5) * head, ey - Math.sin(m.angle - 0.5) * head);
      ctx.lineTo(ex - Math.cos(m.angle + 0.5) * head, ey - Math.sin(m.angle + 0.5) * head);
      ctx.closePath();
      ctx.fillStyle = '#ffd23f';
      ctx.fill();
    },

    drawPalette(st, box) {
      const ctx = R.ctx;
      const p = st.player;
      ctx.fillStyle = 'rgba(12,15,24,0.94)';
      ctx.fillRect(box.x + 3, box.y, box.w - 6, box.h - 3);

      const slot = st.currentSlot();
      const child = st.slotChild(slot);
      const choice = st.ghostChoice();
      const options = child ? [...PO.PART_ORDER, PO.BUILD_REMOVE] : PO.PART_ORDER;
      const chipW = Math.min(70, (box.w - 20) / options.length - 4);
      const chipH = 34;
      const startX = box.x + (box.w - options.length * (chipW + 4) + 4) / 2;
      options.forEach((type, i) => {
        const x = startX + i * (chipW + 4), y = box.y + 6;
        const isRemove = type === PO.BUILD_REMOVE;
        const def = isRemove ? null : PO.PARTS[type];
        const selected = choice === type;
        const current = !choice && child && child.type === type;
        const affordable = isRemove || C.budget.unlimited || def.cost <= p.budget + (child && !child.free ? PO.PARTS[child.type].cost : 0);
        R.roundRect(x, y, chipW, chipH, 6);
        ctx.fillStyle = selected ? '#ffd23f' : current ? U.shade(p.color, -0.3) : 'rgba(255,255,255,0.08)';
        ctx.fill();
        ctx.lineWidth = selected || current ? 2 : 1;
        ctx.strokeStyle = selected ? '#fff' : current ? p.color : 'rgba(255,255,255,0.15)';
        ctx.stroke();
        ctx.globalAlpha = affordable ? 1 : 0.35;
        const label = isRemove ? '拆除' : def.name;
        R.text(label, x + chipW / 2, y + 12, { size: chipW < 52 ? 10 : 12, color: selected ? '#1b1f2a' : '#fff', outline: !selected });
        R.text(isRemove ? '退點' : `${def.cost} 點`, x + chipW / 2, y + 26, { size: 10, color: selected ? '#1b1f2a' : '#b9c2d6', outline: false });
        ctx.globalAlpha = 1;
      });

      R.text(UI.slotDescription(st, slot, child, choice), box.x + box.w / 2, box.y + 56, { size: 13, color: '#e6ebf5', outline: false });
      const nav = navLabels(p.device);
      const keys = p.device.labels.join(' ');
      const help = st.mode === 'edit'
        ? `${nav.left}${nav.right} 選插槽　${nav.up} 換零件　${keys} 放置／綁定（同鍵再按：反向→取消）　${nav.down} 試駕`
        : `${nav.left}${nav.right} 移動　${nav.up} 跳　${keys} 觸發零件　${nav.down} 回組裝`;
      R.text(help, box.x + box.w / 2, box.y + 80, { size: 12, color: '#9aa6bf', outline: false });
    },

    slotDescription(st, slot, child, choice) {
      const slots = st.slots();
      const marker = st.slotMarker();
      const arrow = marker ? DIRECTION_ARROWS[Math.round(U.normAngle(marker.angle) / (Math.PI / 4) + 8) % 8] : '';
      const where = `插槽 ${st.cursor + 1}/${slots.length}　${PO.PARTS[slot.parent.type].name} ${arrow}`;
      if (choice === PO.BUILD_REMOVE) return `${where}　預覽：拆除（含子零件，退 ${PO.Blueprint.refundValue(child)} 點）→ 按動作鍵確認`;
      if (choice) return `${where}　預覽：${PO.PARTS[choice].name}（${PO.PARTS[choice].blurb}）→ 按動作鍵確認並綁定該鍵`;
      if (!child) return `${where}　空插槽`;
      const labels = st.player.device.labels;
      const binds = child.bind.map((b, k) => (b ? `${labels[k]}${PO.PARTS[child.type].polar ? (b > 0 ? '+' : '−') : ''}` : null)).filter(Boolean);
      return `${where}　${PO.PARTS[child.type].name}　綁定：${binds.length ? binds.join(' ') : '無'}`;
    },

    /* ───────── 比賽 ───────── */

    eventCamera(game, vp, dt) {
      const cam = game.camera;
      let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
      game.states.forEach((s) => {
        if (!s.rig || !s.rig.alive) return;
        const p = s.rig.corePosition();
        minX = Math.min(minX, p.x); maxX = Math.max(maxX, p.x);
        minY = Math.min(minY, p.y); maxY = Math.max(maxY, p.y);
      });
      if (minX === Infinity) { minX = maxX = cam.x; minY = maxY = cam.y; }
      minX -= 6; maxX += 6; minY -= 3.5; maxY += 4.5;
      const box = game.level.cameraBox;
      if (box) {
        minX = Math.min(minX, box.minX); maxX = Math.max(maxX, box.maxX);
        minY = Math.min(minY, box.minY); maxY = Math.max(maxY, box.maxY);
      }
      const ts = U.clamp(Math.min(vp.w / (maxX - minX), vp.h / (maxY - minY)), 9, 60);
      const tx = (minX + maxX) / 2, ty = (minY + maxY) / 2;
      const k = game.snapCamera ? 1 : 1 - Math.exp(-dt * 3.5);
      game.snapCamera = false;
      cam.x = U.lerp(cam.x, tx, k);
      cam.y = U.lerp(cam.y, ty, k);
      cam.scale = U.lerp(cam.scale, ts, k);
    },

    drawEvent(game, dt) {
      const vp = { x: 0, y: 0, w: R.w, h: R.h };
      UI.eventCamera(game, vp, dt);
      const shake = game.shake;
      const cam = { x: game.camera.x + (Math.random() - 0.5) * shake, y: game.camera.y + (Math.random() - 0.5) * shake, scale: game.camera.scale };
      const view = R.view(vp, cam);
      R.beginWorld(view, game.eventId);
      R.drawLiveWorld(game.sim, view, { level: game.level });
      UI.drawScavengeHints(game, view);
      R.drawParticles(game.particles);
      R.endWorld();
      const placed = [];
      game.states.forEach((s) => {
        if (!s.rig || !s.rig.alive) return;
        R.drawBadges(s.rig, view, s.player.device.labels, 7);
        const p = s.rig.corePosition();
        const [sx, sy] = view.toScreen(p.x, p.y);
        const [lx, ly] = UI.placeLabel(placed, sx, sy - view.s * 1.1 - 10);
        R.text(s.player.name, lx, ly, { size: 14, color: s.player.color });
        if (!view.contains(p.x, p.y, -20)) UI.offscreenArrow(sx, sy, s.player.color);
      });
      UI.drawEventHud(game);
    },

    /** 名字標籤避開已經放好的標籤：擠在一起時往上疊一行，而不是互相蓋住。 */
    placeLabel(placed, x, y) {
      const LABEL_W = 34, LINE_H = 17;
      let ly = y;
      for (let guard = 0; guard < 4; guard++) {
        const hit = placed.some((q) => Math.abs(q.x - x) < LABEL_W && Math.abs(q.y - ly) < LINE_H);
        if (!hit) break;
        ly -= LINE_H;
      }
      placed.push({ x, y: ly });
      return [x, ly];
    },

    drawScavengeHints(game, view) {
      const ctx = R.ctx;
      const hintsPerCluster = new Map();
      game.states.forEach((s) => {
        if (!s.nearCluster || !s.rig) return;
        const stack = hintsPerCluster.get(s.nearCluster) || 0;
        hintsPerCluster.set(s.nearCluster, stack + 1);
        const q = s.nearCluster.root.body.getWorldCenter();
        const pulse = 0.55 + 0.1 * Math.sin(game.elapsed * 6);
        ctx.beginPath();
        ctx.arc(q.x, q.y, pulse, 0, TAU);
        ctx.lineWidth = 2.5 / view.s;
        ctx.strokeStyle = s.player.color;
        ctx.setLineDash([0.15, 0.12]);
        ctx.stroke();
        ctx.setLineDash([]);
        if (s.scavenge.t > 0) {
          const p = s.rig.corePosition();
          ctx.beginPath();
          ctx.arc(p.x, p.y, 0.9, Math.PI / 2, Math.PI / 2 - TAU * (s.scavenge.t / C.scavengeHoldSeconds), true);
          ctx.lineWidth = 6 / view.s;
          ctx.strokeStyle = '#ffffff';
          ctx.stroke();
        } else {
          const [sx, sy] = view.toScreen(q.x, q.y + 0.9);
          R.worldText(`${s.player.name} 按住 ${navLabels(s.player.device).down} 撿起`, sx, sy - stack * 16, { size: 12, color: s.player.color });
        }
      });
    },

    offscreenArrow(sx, sy, color) {
      const ctx = R.ctx;
      const m = 30;
      const x = U.clamp(sx, m, R.w - m), y = U.clamp(sy, m, R.h - m);
      const a = Math.atan2(sy - y, sx - x);
      ctx.save();
      ctx.translate(x, y);
      ctx.rotate(a);
      ctx.beginPath();
      ctx.moveTo(14, 0); ctx.lineTo(-8, -10); ctx.lineTo(-8, 10); ctx.closePath();
      ctx.fillStyle = color;
      ctx.fill();
      ctx.restore();
    },

    drawEventHud(game) {
      const L = PO.LEVELS[game.eventId];
      const ctx = R.ctx;
      R.roundRect(R.w / 2 - 150, 8, 300, 52, 10);
      ctx.fillStyle = 'rgba(12,15,24,0.75)';
      ctx.fill();
      R.text(`第 ${game.round + 1}/${game.eventOrder.length} 局　${L.name}`, R.w / 2, 24, { size: 15 });
      const timeText = game.sub === 'countdown' ? '準備' : game.sub === 'outro' ? '結束' : formatTime(game.timer);
      R.text(timeText, R.w / 2, 46, { size: 20, color: game.timer < 10 && game.sub === 'play' ? '#ff6b6b' : '#ffd23f' });

      if (game.sub === 'countdown') {
        R.text(String(Math.max(1, Math.ceil(game.timer))), R.w / 2, R.h / 2 - 30, { size: 120, color: '#ffd23f' });
        R.text(L.intro, R.w / 2, R.h / 2 + 50, { size: 22 });
      }
      game.states.forEach((s, i) => UI.playerCard(game, s, i));
    },

    playerCard(game, s, i) {
      const ctx = R.ctx;
      const right = i % 2 === 1;
      const bottom = i >= 2;
      const x = right ? R.w - CARD_W - 12 : 12;
      const y = bottom ? R.h - CARD_H - 12 : 12;
      const warn = s.rig && s.rig.alive && s.rig.insts.some((inst) => inst.stress > 0.75);
      R.roundRect(x, y, CARD_W, CARD_H, 10);
      ctx.fillStyle = 'rgba(12,15,24,0.78)';
      ctx.fill();
      ctx.lineWidth = warn ? 3 : 2;
      ctx.strokeStyle = warn && Math.floor(game.elapsed * 10) % 2 ? '#ff3b3b' : s.player.color;
      ctx.stroke();
      R.text(`${s.player.name}`, x + 12, y + 17, { size: 16, align: 'left', color: s.player.color });
      R.text(game.level.hud(s), x + 52, y + 17, { size: 14, align: 'left' });
      if (!s.rig && !s.eliminated) R.text('重生中…', x + CARD_W - 12, y + 17, { size: 12, align: 'right', color: '#b9c2d6' });
      if (warn) R.text('⚠ 快斷了', x + CARD_W - 12, y + 17, { size: 12, align: 'right', color: '#ff6b6b' });

      const counts = new Array(PO.ACTION_COUNT).fill(0);
      PO.Blueprint.forEach(s.blueprint, (n) => n.bind.forEach((b, k) => { if (b) counts[k]++; }));
      const cur = s.player.device.cur;
      counts.forEach((c, k) => {
        const bx = x + 26 + k * 50, by = y + 48;
        keyBadge(bx, by, 11, PO.KEY_COLORS[k], s.player.device.labels[k], cur.actions[k]);
        R.text(`×${c}`, bx + 15, by, { size: 12, align: 'left', color: '#cfd6e6', outline: false });
      });
    },

    /* ───────── 重播投票 ───────── */

    drawVote(game, dt) {
      const v = game.vote;
      const n = game.players.length;
      const res = game.lastResults;
      const sub = n > 1 ? (v.revealed ? '投票結果' : '←→ 選擇　動作鍵 投票（不能投自己）') : '單人模式：只看重播';
      topBar(`🎬 精彩重播＆人氣投票　${res.name}`, v.revealed ? '' : formatTime(game.timer), sub);

      const medals = ['🥇', '🥈', '🥉', '　'];
      const line = res.rows.map((r) => `${medals[r.place] || ''}${game.players[r.idx].name} +${r.gain}（${r.detail}）`).join('　');
      const ctx = R.ctx;
      ctx.fillStyle = 'rgba(12,15,24,0.85)';
      ctx.fillRect(0, TOP_BAR, R.w, 30);
      R.text(`本局名次：${line}`, R.w / 2, TOP_BAR + 15, { size: 14, outline: false });

      const area = { x: 0, y: TOP_BAR + 30 + GAP, w: R.w, h: R.h - TOP_BAR - 30 - GAP - 34 };
      layout(n, area).forEach((vp, i) => UI.drawClip(game, i, vp, dt));

      const standings = game.standings().map(({ p, total }) => `${p.name} ${total} 分（競技 ${p.comp}＋人氣 ${p.votes}）`).join('　　');
      ctx.fillStyle = 'rgba(12,15,24,0.9)';
      ctx.fillRect(0, R.h - 34, R.w, 34);
      R.text(`總分　${standings}`, R.w / 2, R.h - 17, { size: 14, outline: false });
    },

    drawClip(game, i, vp, dt) {
      const ctx = R.ctx;
      const v = game.vote;
      const clip = game.clips[i];
      const player = game.players[i];
      if (clip) {
        const { bodies, focus } = PO.Playback.bodiesAt(clip, v.clock);
        const target = focus || v.cams[i] || { x: 0, y: 2 };
        const cam = v.cams[i] || { x: target.x, y: target.y, scale: vp.w / 14 };
        const k = 1 - Math.exp(-dt * 6);
        cam.x = U.lerp(cam.x, target.x, k);
        cam.y = U.lerp(cam.y, target.y + 0.8, k);
        cam.scale = Math.min(vp.w / 14, vp.h / 8);
        v.cams[i] = cam;
        const view = R.view(vp, cam);
        R.beginWorld(view, game.eventId);
        if (game.replayLevel) R.drawDecor(game.replayLevel, view, 0, 'back');
        R.drawReplayWorld(game.replayRegistry, bodies, view);
        R.endWorld();
      } else {
        R.beginWorld(R.view(vp, { x: 0, y: 0, scale: 30 }), 'replay');
        R.endWorld();
        R.text('（沒有片段）', vp.x + vp.w / 2, vp.y + vp.h / 2, { size: 16 });
      }

      ctx.lineWidth = 3;
      ctx.strokeStyle = player.color;
      ctx.strokeRect(vp.x + 1.5, vp.y + 1.5, vp.w - 3, vp.h - 3);
      R.text(`${player.name} 的高光時刻`, vp.x + 12, vp.y + 18, { size: 16, align: 'left', color: player.color });
      R.text('0.5x 慢動作', vp.x + vp.w - 12, vp.y + 18, { size: 12, align: 'right', color: '#b9c2d6' });

      const voters = v.ballots.map((b, j) => ({ b, j })).filter(({ b }) => (b.choice >= 0 ? b.choice : b.cursor) === i);
      voters.forEach(({ b, j }, idx) => {
        const bx = vp.x + 20 + idx * 64, by = vp.y + vp.h - 22;
        R.roundRect(bx - 14, by - 12, 56, 24, 8);
        ctx.fillStyle = b.choice >= 0 ? game.players[j].color : 'rgba(12,15,24,0.7)';
        ctx.fill();
        ctx.lineWidth = 2;
        ctx.strokeStyle = game.players[j].color;
        ctx.stroke();
        R.text(`${game.players[j].name}${b.choice >= 0 ? ' ✓' : ' ?'}`, bx + 14, by, { size: 12 });
      });
      if (v.revealed && v.tally && game.players.length > 1) {
        R.text(`★ +${v.tally[i]} 票`, vp.x + vp.w / 2, vp.y + vp.h / 2, { size: 44, color: '#ffd23f' });
      }
    },

    drawBanners(game) {
      game.banners.forEach((b, i) => {
        const alpha = U.clamp(b.t / 0.4, 0, 1);
        R.ctx.globalAlpha = alpha;
        R.text(b.text, R.w / 2, 110 + i * 42, { size: 28, color: b.color });
        R.ctx.globalAlpha = 1;
      });
    },
  };

  let clock = 0;
  function uiClock() { return clock; }
  UI.tick = (dt) => { clock += dt; };

  PO.UI = UI;
})();
