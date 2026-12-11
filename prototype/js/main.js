/* 進入點：主迴圈、DOM 介面（大廳、暫停、結算、F2 調整面板）。 */
(function () {
  const C = PO.CONFIG;
  const $ = (id) => document.getElementById(id);
  const MAX_FRAME_DT = 0.05;
  const SLOT_COUNT = 4;
  const KEY_NAMES = { ArrowUp: '↑', ArrowDown: '↓', ArrowLeft: '←', ArrowRight: '→' };
  const keyName = (code) => KEY_NAMES[code] || code.replace(/^Key/, '');

  PO.Render.init($('game'));
  window.addEventListener('resize', () => PO.Render.resize());
  const input = new PO.InputManager(window);
  const game = new PO.Game(input);
  PO.game = game;
  const unlockAudio = () => PO.sfx.unlock();
  window.addEventListener('keydown', unlockAudio);
  window.addEventListener('pointerdown', unlockAudio);

  /* ───────── 設定 ───────── */

  const form = $('settings');

  function readSettings() {
    const f = form.elements;
    const num = (name, fallback) => {
      const v = Number(f[name].value);
      return Number.isFinite(v) && v > 0 ? v : fallback;
    };
    C.events = [...form.querySelectorAll('input[name="ev"]:checked')].map((el) => el.value);
    C.durations.event = num('event', 60);
    C.durations.build = num('build', 60);
    C.durations.rebuild = num('rebuild', 25);
    C.budget.unlimited = f.budgetMode.value === 'unlimited';
    C.budget.initial = num('budget', 12);
    C.budget.perRound = Math.max(0, Number(f.perRound.value) || 0);
    C.breakMultiplier = Number(f.breakMul.value);
    C.motorMultiplier = Number(f.motorMul.value);
    f.breakOut.value = C.breakMultiplier.toFixed(1);
    f.motorOut.value = C.motorMultiplier.toFixed(1);
  }
  form.addEventListener('input', readSettings);
  form.addEventListener('change', (e) => {
    if (e.target.type === 'range' || e.target.type === 'checkbox' || e.target.tagName === 'SELECT') e.target.blur();
  });
  readSettings();

  /* ───────── 大廳 ───────── */

  let lobbySignature = '';

  function renderLobby() {
    const pads = input.devices.filter((d) => d.gamepad !== undefined && d.connected);
    const sig = game.players.map((p) => p.device.id).join(',') + '|' + pads.map((d) => d.id).join(',');
    if (sig === lobbySignature) return;
    lobbySignature = sig;

    const slots = [];
    for (let i = 0; i < SLOT_COUNT; i++) {
      const p = game.players[i];
      if (!p) {
        slots.push('<div class="slot empty">等待加入…</div>');
        continue;
      }
      const leaveKey = p.device.keyboard ? keyName(p.device.keyboard.down) : '↓';
      slots.push(`<div class="slot" style="--c:${p.color}">
        <b>${p.name}</b><span>${p.device.name}</span>
        <small>${p.device.hint}</small>
        <small>動作鍵：${p.device.labels.join('　')}</small>
        <em>按 ${leaveKey} 退出</em></div>`);
    }
    $('slots').innerHTML = slots.join('');

    const help = PO.KEY_SCHEMES.map((s) => `<li>${s.name}：按 <kbd>${keyName(s.up)}</kbd> 加入　動作鍵 ${s.labels.map((l) => `<kbd>${l}</kbd>`).join('')}</li>`);
    help.push(`<li>手把：按 <kbd>A</kbd> 加入（目前偵測到 ${pads.length} 支，沒反應的話先隨便按一顆鍵喚醒）</li>`);
    help.push('<li>一個人也能開始，用來先熟悉組裝與試駕。</li>');
    $('joinHelp').innerHTML = help.join('');
  }

  function tryStart() {
    readSettings();
    if (!C.events.length) {
      $('lobbyMsg').textContent = '至少要勾選一個比賽項目';
      return;
    }
    if (!game.startMatch()) $('lobbyMsg').textContent = '請先加入至少一位玩家';
  }

  $('startBtn').addEventListener('click', tryStart);

  /* ───────── 結算 ───────── */

  function renderFinal() {
    const rows = game.standings();
    const topVotes = Math.max(...game.players.map((p) => p.votes));
    const popular = game.players.filter((p) => p.votes === topVotes && topVotes > 0);
    const champion = rows[0];
    const table = rows.map(({ p, total }, i) => `<tr>
      <td>${i + 1}</td><td class="name" style="color:${p.color}">${p.name}（${p.device.name}）</td>
      <td>${p.comp}</td><td>${p.votes}</td><td><b>${total}</b></td></tr>`).join('');
    $('finalBody').innerHTML = `
      <div class="awards">
        <div class="award">🏆 總冠軍<b style="color:${champion.p.color}">${champion.p.name}　${champion.total} 分</b></div>
        <div class="award">⭐ 最佳設計獎（人氣最高）<b>${popular.length ? popular.map((p) => `<span style="color:${p.color}">${p.name}</span>`).join('、') + `　${topVotes} 票` : '這場沒有人投票'}</b></div>
      </div>
      <table class="results">
        <tr><th>名次</th><th>玩家</th><th>競技分</th><th>人氣票</th><th>總分</th></tr>${table}
      </table>`;
    PO.sfx.fanfare();
  }

  $('againBtn').addEventListener('click', () => game.startMatch());
  $('finalLobbyBtn').addEventListener('click', () => game.toLobby());

  /* ───────── 暫停 ───────── */

  $('resumeBtn').addEventListener('click', () => game.togglePause());
  $('pauseLobbyBtn').addEventListener('click', () => game.toLobby());

  /* ───────── F2 即時調整 ───────── */

  const tuneBreak = $('tuneBreak'), tuneMotor = $('tuneMotor');

  function syncTuning() {
    tuneBreak.value = C.breakMultiplier;
    tuneMotor.value = C.motorMultiplier;
    $('tuneBreakOut').textContent = C.breakMultiplier.toFixed(1);
    $('tuneMotorOut').textContent = C.motorMultiplier.toFixed(1);
  }

  function applyTuning() {
    C.breakMultiplier = Number(tuneBreak.value);
    C.motorMultiplier = Number(tuneMotor.value);
    form.elements.breakMul.value = C.breakMultiplier;
    form.elements.motorMul.value = C.motorMultiplier;
    readSettings();
    syncTuning();
  }
  tuneBreak.addEventListener('input', applyTuning);
  tuneMotor.addEventListener('input', applyTuning);

  /* 其他數值：由 tuning.js 的 PO.TUNING_PANEL 產生欄位 */
  const fieldBox = $('tuneFields');
  let lastGroup = null;
  PO.TUNING_PANEL.forEach((item) => {
    if (item.group !== lastGroup) {
      const h = document.createElement('div');
      h.className = 'tune-group';
      h.textContent = item.group;
      fieldBox.appendChild(h);
      lastGroup = item.group;
    }
    const label = document.createElement('label');
    label.textContent = item.label;
    const box = document.createElement('input');
    box.type = 'number';
    box.step = item.step;
    box.dataset.path = item.path;
    box.addEventListener('input', () => {
      const v = Number(box.value);
      if (box.value !== '' && Number.isFinite(v)) PO.tuning.set(item.path, v);
    });
    label.appendChild(box);
    fieldBox.appendChild(label);
  });

  /** 改過的欄位加上外框，提醒哪些數值跟 tuning.js 不一樣。 */
  function markChanged() {
    fieldBox.querySelectorAll('input').forEach((box) => {
      box.classList.toggle('changed', PO.tuning.get(box.dataset.path) !== PO.tuning.get(box.dataset.path, PO.tuning.defaults));
    });
  }
  function syncFields() {
    fieldBox.querySelectorAll('input').forEach((box) => { box.value = PO.tuning.get(box.dataset.path); });
    markChanged();
  }
  fieldBox.addEventListener('input', markChanged);

  /* 把改過的數值複製出來：貼回 tuning.js 對應的位置，或當成批次模擬的 PO_TUNE */
  $('tuneCopy').addEventListener('click', async () => {
    const list = PO.tuning.changed();
    const msg = $('tuneMsg');
    if (!list.length) { msg.textContent = '沒有改過的數值。'; return; }
    const text = [
      '// 改過的數值（js/tuning.js 原本 → 現在）',
      ...list.map((c) => `// ${c.path}: ${c.from} → ${c.to}`),
      `PO_TUNE="${list.map((c) => `${c.path}=${c.to}`).join(',')}"`,
    ].join('\n');
    try {
      await navigator.clipboard.writeText(text);
      msg.textContent = `已複製 ${list.length} 個改過的數值。`;
    } catch (e) {
      console.log(text);
      msg.textContent = '瀏覽器不允許寫入剪貼簿，已印在主控台（F12）。';
    }
  });

  function toggleTuning() {
    syncTuning();
    syncFields();
    $('tuning').classList.toggle('hidden');
  }

  /* ───────── 階段切換 ───────── */

  game.on('phase', (phase) => {
    $('lobby').classList.toggle('hidden', phase !== 'lobby');
    $('final').classList.toggle('hidden', phase !== 'final');
    $('lobbyMsg').textContent = '';
    if (document.activeElement && document.activeElement !== document.body) document.activeElement.blur();
    if (phase === 'lobby') lobbySignature = '';
    if (phase === 'final') renderFinal();
  });
  game.on('pause', (paused) => $('pause').classList.toggle('hidden', !paused));

  /* ───────── 主迴圈 ───────── */

  let last = performance.now();
  function frame(now) {
    const dt = Math.min(MAX_FRAME_DT, (now - last) / 1000);
    last = now;
    input.poll();
    if (input.pressed(PO.GLOBAL_KEYS.tuning)) toggleTuning();
    if (game.phase === 'lobby') renderLobby();
    game.update(dt);
    PO.UI.tick(dt);
    PO.UI.draw(game, dt);
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
})();
