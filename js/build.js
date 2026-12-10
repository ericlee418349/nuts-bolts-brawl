/*
 * 組裝工作台（每位玩家一個分割畫面）。
 * 組裝模式：機體靜止顯示，游標在插槽間移動，↑ 輪換預覽零件，動作鍵放置並綁定。
 * 試駕模式：用藍圖副本生成機體在沙盒裡跑，撞斷也不影響真正的藍圖。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const U = PO.util;
  const BP = PO.Blueprint;
  const MESSAGE_SECONDS = 1.6;
  const REMOVE = 'remove';

  class BuildStation {
    constructor(game, player) {
      this.game = game;
      this.player = player;
      this.mode = 'edit';
      this.cursor = 0;
      this.ghostIndex = -1;
      this.message = null;
      this.messageTimer = 0;
      this.camera = { x: 0, y: 1.5, scale: 50 };
      this.cameraSnapped = false;
      this.accumulator = 0;
      this.particles = [];
      this.rebuild();
    }

    slots() { return BP.listSlots(this.player.blueprint); }

    currentSlot() {
      const slots = this.slots();
      this.cursor = U.clamp(this.cursor, 0, slots.length - 1);
      return slots[this.cursor];
    }

    slotChild(slot) { return slot.parent.children[slot.socket]; }

    ghostOptions(slot) {
      const child = this.slotChild(slot);
      return child ? [...PO.PART_ORDER.filter((t) => t !== child.type), REMOVE] : PO.PART_ORDER.slice();
    }

    ghostChoice() {
      if (this.ghostIndex < 0) return null;
      return this.ghostOptions(this.currentSlot())[this.ghostIndex] ?? null;
    }

    ghostSpec() {
      const choice = this.ghostChoice();
      if (!choice) return null;
      const slot = this.currentSlot();
      const child = this.slotChild(slot);
      const base = { parentNode: slot.parent, socket: slot.socket };
      if (choice === REMOVE) return { ...base, node: child, mode: 'remove' };
      if (child) return { ...base, node: BP.replaceType(child, choice).node, mode: 'replace' };
      return { ...base, node: BP.createNode(choice), mode: 'add' };
    }

    rebuild() {
      this.sim = new PO.Sim({ gravity: C.gravity });
      this.level = PO.LEVELS.sandbox.create(this.sim);
      const edit = this.mode === 'edit';
      const blueprint = edit ? this.player.blueprint : BP.clone(this.player.blueprint);
      this.rig = new PO.Rig(this.sim, blueprint, {
        playerIndex: this.player.index, color: this.player.color,
        x: 0, groundY: 0, ghost: edit ? this.ghostSpec() : null,
      });
      this.accumulator = 0;
    }

    say(text, isError = false) {
      this.message = { text, isError };
      this.messageTimer = MESSAGE_SECONDS;
      if (isError) PO.sfx.error();
    }

    update(dt) {
      const dev = this.player.device;
      this.messageTimer -= dt;
      if (this.mode === 'edit') this.updateEdit(dev);
      else this.updateTest(dev, dt);
      PO.Effects.updateParticles(this.particles, dt);
    }

    updateEdit(dev) {
      const e = dev.edges;
      let changed = false;
      if (e.left || e.right) {
        const n = this.slots().length;
        this.cursor = (this.cursor + (e.right ? 1 : -1) + n) % n;
        this.ghostIndex = -1;
        changed = true;
        PO.sfx.tick();
      }
      if (e.up) {
        const options = this.ghostOptions(this.currentSlot());
        this.ghostIndex = this.ghostIndex + 1 >= options.length ? -1 : this.ghostIndex + 1;
        changed = true;
        PO.sfx.tick();
      }
      e.actions.forEach((pressed, k) => { if (pressed && this.onAction(k)) changed = true; });
      if (e.down) {
        this.mode = 'test';
        this.cameraSnapped = false;
        changed = true;
      }
      if (changed) this.rebuild();
    }

    onAction(k) {
      const slot = this.currentSlot();
      const child = this.slotChild(slot);
      const choice = this.ghostChoice();
      if (choice) return this.applyChoice(slot, child, choice, k);
      if (child && PO.isActuated(child.type)) {
        BP.cycleBinding(child, k);
        PO.sfx.tick();
        return true;
      }
      this.say(child ? '配重塊沒有動力，不需要綁鍵' : '先按 ↑ 選要裝的零件', true);
      return false;
    }

    applyChoice(slot, child, choice, k) {
      const budgeted = !C.budget.unlimited;
      if (choice === REMOVE) {
        if (budgeted) this.player.budget += BP.refundValue(child);
        slot.parent.children[slot.socket] = null;
        this.ghostIndex = -1;
        PO.sfx.clack();
        return true;
      }
      const def = PO.PARTS[choice];
      const { node, dropped } = child ? BP.replaceType(child, choice) : { node: BP.createNode(choice), dropped: [] };
      const removedCount = child ? 1 + dropped.reduce((s, d) => s + BP.countParts(d), 0) : 0;
      if (BP.countParts(this.player.blueprint) - removedCount + 1 > C.maxParts) {
        this.say(`零件上限 ${C.maxParts} 個`, true);
        return false;
      }
      const refund = child ? (child.free ? 0 : PO.PARTS[child.type].cost) + dropped.reduce((s, d) => s + BP.refundValue(d), 0) : 0;
      const delta = def.cost - refund;
      if (budgeted && delta > this.player.budget) {
        this.say('點數不足', true);
        return false;
      }
      if (budgeted) this.player.budget -= delta;
      if (PO.isActuated(choice) && !BP.hasBinding(node)) node.bind[k] = 1;
      slot.parent.children[slot.socket] = node;
      this.ghostIndex = -1;
      PO.sfx.pop();
      return true;
    }

    updateTest(dev, dt) {
      if (dev.edges.down) {
        this.mode = 'edit';
        this.cameraSnapped = false;
        this.rebuild();
        return;
      }
      this.rig.input = dev.cur;
      const h = 1 / C.physicsHz;
      this.accumulator += dt;
      let steps = 0;
      while (this.accumulator >= h && steps < C.maxStepsPerFrame) {
        this.sim.step(h);
        this.accumulator -= h;
        steps++;
      }
      if (steps >= C.maxStepsPerFrame) this.accumulator = 0;
      PO.Effects.consume(this.sim.drainEffects(), { particles: this.particles });
      if (this.rig.corrupt || this.rig.corePosition().y < this.level.killY) this.rebuild();
    }

    destroy() {
      this.sim = null;
      this.rig = null;
    }

    /** 組裝模式框住整台機體；試駕模式跟著核心走。 */
    updateCamera(vp, dt) {
      const cam = this.camera;
      let tx, ty, ts;
      if (this.mode === 'edit') {
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
        this.rig.insts.forEach((i) => {
          const p = i.body.getWorldCenter();
          minX = Math.min(minX, p.x); maxX = Math.max(maxX, p.x);
          minY = Math.min(minY, p.y); maxY = Math.max(maxY, p.y);
        });
        const pad = 1.7;
        tx = (minX + maxX) / 2;
        ty = (minY + maxY) / 2;
        ts = U.clamp(Math.min(vp.w / (maxX - minX + pad * 2), vp.h / (maxY - minY + pad * 2)), 22, 110);
      } else {
        const p = this.rig.corePosition();
        tx = p.x; ty = p.y + 1;
        ts = Math.min(vp.w / 15, vp.h / 8.5);
      }
      const k = this.cameraSnapped ? 1 - Math.exp(-dt * 8) : 1;
      cam.x = U.lerp(cam.x, tx, k);
      cam.y = U.lerp(cam.y, ty, k);
      cam.scale = U.lerp(cam.scale, ts, k);
      this.cameraSnapped = true;
    }

    /** 目前插槽在世界中的位置與朝向，用來畫選取標記。 */
    slotMarker() {
      const slot = this.currentSlot();
      const inst = this.rig.insts.find((i) => i.node === slot.parent);
      if (!inst) return null;
      const sock = inst.def.sockets[slot.socket];
      const p = inst.body.getWorldPoint(globalThis.planck.Vec2(sock.x, sock.y));
      return { x: p.x, y: p.y, angle: inst.body.getAngle() + sock.a, occupied: !!this.slotChild(slot) };
    }
  }

  PO.BuildStation = BuildStation;
  PO.BUILD_REMOVE = REMOVE;
})();
