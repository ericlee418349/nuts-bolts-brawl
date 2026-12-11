/*
 * 義肢機體：把藍圖生成為 planck 剛體 + 關節，處理按鍵巨集驅動、斷肢、撿零件。
 * 同一台機體的所有 fixture 共用負的 groupIndex → 自己的零件互不碰撞（穩定性優先）。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const U = PO.util;
  const V = (x, y) => globalThis.planck.Vec2(x, y);
  const SPAWN_LIFT = 5;
  const GROUND_CLEARANCE = 0.12;

  const scaled = (perKg, max, mass) => Math.min(perKg * mass, max) * C.motorMultiplier;

  class Rig {
    /**
     * opts: { playerIndex, color, x, groundY, ghost: { parentNode, socket, node, mode } }
     */
    constructor(sim, blueprint, opts) {
      this.sim = sim;
      this.blueprint = blueprint;
      this.playerIndex = opts.playerIndex;
      this.color = opts.color;
      this.group = -(opts.playerIndex + 1);
      this.ghostSpec = opts.ghost || null;
      this.insts = [];
      this.core = null;
      this.input = Rig.emptyInput();
      this.prevActions = new Array(PO.ACTION_COUNT).fill(false);
      this.jumpCooldown = 0;
      this.breakCooldown = 0;
      this.totalMass = 1;
      this.impactAccum = 0;
      this.breakEvents = 0;
      this.lastHit = null;
      this.alive = true;
      this.grounded = false;
      this.corrupt = false;
      this.spawn(opts.x, opts.groundY);
      sim.rigs.push(this);
    }

    static emptyInput() {
      return { left: false, right: false, up: false, down: false, actions: new Array(PO.ACTION_COUNT).fill(false) };
    }

    static subtree(inst) {
      const out = [];
      const walk = (i) => { out.push(i); i.children.forEach(walk); };
      walk(inst);
      return out;
    }

    makeInst(node, parent, socket) {
      const def = PO.PARTS[node.type];
      return {
        node, def, type: node.type,
        body: null, joint: null,
        parent, socket, children: [],
        rig: this, cluster: null,
        spawnTime: this.sim.time,
        stress: 0, active: false, ghost: false,
        subtreeMass: 0, breakMass: 1, hitImpulse: 0,
        fuel: def.fuel || 0, locked: false,
        grip: def.drive === 'grab' ? { closed: false, joint: null, cooldown: 0 } : null,
      };
    }

    partUserData(inst) {
      return { kind: 'part', inst, color: this.color, partType: inst.type };
    }

    spawn(x, groundY) {
      const planck = globalThis.planck;
      const core = this.makeInst(this.blueprint, null, -1);
      const body = this.sim.world.createBody({ type: 'dynamic', position: V(x, groundY + SPAWN_LIFT), angularDamping: 0.05 });
      body.createFixture(planck.Circle(C.core.radius), {
        density: C.core.density, friction: C.core.friction,
        filterGroupIndex: this.group, userData: { kind: 'part', inst: core },
      });
      body.setUserData(this.partUserData(core));
      this.sim.register(body);
      core.body = body;
      this.core = core;
      this.insts.push(core);
      this.spawnChildren(core);
      this.placeOnGround(groundY);
      this.recomputeMass();
    }

    spawnChildren(inst) {
      inst.node.children.forEach((child, i) => {
        const g = this.ghostSpec;
        if (g && g.parentNode === inst.node && g.socket === i) {
          if (g.node) this.spawnChild(inst, i, g.node, g.mode);
          return;
        }
        if (child) this.spawnChild(inst, i, child, inst.ghost);
      });
    }

    spawnChild(parentInst, socket, node, ghost) {
      const planck = globalThis.planck;
      const def = PO.PARTS[node.type];
      const sock = parentInst.def.sockets[socket];
      const pb = parentInst.body;
      const attach = pb.getWorldPoint(V(sock.x, sock.y));
      const angle = pb.getAngle() + sock.a;
      const dir = V(Math.cos(angle), Math.sin(angle));
      const origin = V(attach.x + dir.x * def.offset, attach.y + dir.y * def.offset);
      const inst = this.makeInst(node, parentInst, socket);
      inst.ghost = ghost || false;

      const body = this.sim.world.createBody({
        type: 'dynamic', position: origin, angle, angularDamping: 0.05,
        linearVelocity: Rig.pointVelocity(pb, origin),
        angularVelocity: pb.getAngularVelocity(),
      });
      def.shapes.forEach((s) => {
        const shape = s.circle
          ? planck.Circle(V(s.circle[0], s.circle[1]), s.circle[2])
          : planck.Box(s.box[0], s.box[1], V(s.box[2], s.box[3]), 0);
        body.createFixture(shape, {
          density: def.density, friction: def.friction, restitution: 0.05,
          filterGroupIndex: this.group, userData: { kind: 'part', inst },
        });
      });
      Rig.clampMassRatio(body, pb);
      body.setUserData(this.partUserData(inst));
      this.sim.register(body);
      inst.body = body;
      inst.joint = this.sim.world.createJoint(Rig.createJoint(def, pb, body, attach, origin, dir));

      parentInst.children.push(inst);
      this.insts.push(inst);
      this.spawnChildren(inst);
      return inst;
    }

    static createJoint(def, parentBody, body, attach, origin, dir) {
      const planck = globalThis.planck;
      switch (def.joint) {
        case 'revolute':
          return new planck.RevoluteJoint({
            enableLimit: !!def.limit, lowerAngle: -(def.limit || 0), upperAngle: def.limit || 0,
            enableMotor: true, maxMotorTorque: 0, motorSpeed: 0,
          }, parentBody, body, origin);
        case 'prismatic':
          return new planck.PrismaticJoint({
            enableLimit: true, lowerTranslation: 0, upperTranslation: def.stroke,
            enableMotor: true, maxMotorForce: 0, motorSpeed: 0,
          }, parentBody, body, attach, dir);
        default:
          return new planck.WeldJoint({}, parentBody, body, attach);
      }
    }

    /** 規格 5.2：子節點質量不得超過父節點的 1.5 倍，避免長鏈條解算暴衝。 */
    static clampMassRatio(body, parentBody) {
      const limit = C.massRatioLimit * parentBody.getMass();
      const mass = body.getMass();
      if (mass <= limit) return;
      const k = limit / mass;
      for (let f = body.getFixtureList(); f; f = f.getNext()) f.setDensity(f.getDensity() * k);
      body.resetMassData();
    }

    static pointVelocity(body, point) {
      const v = body.getLinearVelocity();
      const w = body.getAngularVelocity();
      const c = body.getWorldCenter();
      return V(v.x - w * (point.y - c.y), v.y + w * (point.x - c.x));
    }

    placeOnGround(groundY) {
      const minY = Math.min(...this.insts.map((i) => PO.Sim.bodyMinY(i.body)));
      this.translate(0, groundY + GROUND_CLEARANCE - minY);
    }

    translate(dx, dy) {
      this.insts.forEach((i) => {
        const p = i.body.getPosition();
        i.body.setTransform(V(p.x + dx, p.y + dy), i.body.getAngle());
      });
    }

    recomputeMass() {
      this.totalMass = this.insts.reduce((m, i) => m + i.body.getMass(), 0);
      const accumulate = (inst) => {
        inst.subtreeMass = inst.body.getMass() + inst.children.reduce((m, c) => m + accumulate(c), 0);
        return inst.subtreeMass;
      };
      accumulate(this.core);
      this.insts.forEach((inst) => {
        if (inst === this.core) return;
        inst.breakMass = Math.max(inst.subtreeMass, this.totalMass - inst.subtreeMass, C.minRestMass);
      });
    }

    centerOfMass() {
      let x = 0, y = 0;
      this.insts.forEach((i) => {
        const c = i.body.getWorldCenter(), m = i.body.getMass();
        x += c.x * m; y += c.y * m;
      });
      return V(x / this.totalMass, y / this.totalMass);
    }

    isGrounded() {
      for (const inst of this.insts) {
        for (let ce = inst.body.getContactList(); ce; ce = ce.next) {
          const c = ce.contact;
          if (!c.isTouching() || c.getFixtureA().isSensor() || c.getFixtureB().isSensor()) continue;
          const oud = ce.other.getUserData();
          if (oud && oud.inst && oud.inst.rig === this) continue;
          return true;
        }
      }
      return false;
    }

    applyControls(dt) {
      if (!this.alive) return;
      const inp = this.input;
      const core = this.core.body;
      const cc = C.core;
      this.grounded = this.isGrounded();

      const dir = (inp.right ? 1 : 0) - (inp.left ? 1 : 0);
      const maxSpeed = cc.maxMoveSpeed * Math.min(1, Math.sqrt(cc.speedMassRef / this.totalMass));
      if (dir !== 0 && core.getLinearVelocity().x * dir < maxSpeed) {
        const accel = cc.moveAccel * (this.grounded ? 1 : cc.airAccelRatio);
        core.applyForceToCenter(V(dir * accel * this.totalMass, 0), true);
      }

      this.jumpCooldown -= dt;
      if (inp.up && this.jumpCooldown <= 0 && this.grounded) this.jump();

      const pressed = inp.actions;
      this.insts.forEach((inst) => this.driveInst(inst, pressed, dt));
      for (let k = 0; k < PO.ACTION_COUNT; k++) this.prevActions[k] = pressed[k];
    }

    /** 保底機制：整台機體一起往上跳；嚴重翻覆時順便以剛體方式轉回正。 */
    jump() {
      const cc = C.core;
      this.jumpCooldown = cc.jumpCooldown;
      const tilt = U.normAngle(this.core.body.getAngle());
      const w = Math.abs(tilt) > cc.selfRightAngle ? -Math.sign(tilt) * cc.selfRightSpeed : 0;
      const com = this.centerOfMass();
      this.insts.forEach((inst) => {
        const b = inst.body;
        const v = b.getLinearVelocity();
        const c = b.getWorldCenter();
        b.setLinearVelocity(V(v.x - w * (c.y - com.y), Math.max(v.y, cc.jumpSpeed) + w * (c.x - com.x)));
        b.setAngularVelocity(b.getAngularVelocity() + w);
      });
      const p = this.core.body.getPosition();
      this.sim.effects.push({ type: 'jump', x: p.x, y: p.y, playerIndex: this.playerIndex });
    }

    driveInst(inst, pressed, dt) {
      const def = inst.def;
      if (!def.drive) return;
      let drive = 0, any = false, rising = false;
      inst.node.bind.forEach((b, k) => {
        if (!b || !pressed[k]) return;
        drive += b;
        any = true;
        if (!this.prevActions[k]) rising = true;
      });
      drive = U.clamp(drive, -1, 1);
      inst.active = any;
      const j = inst.joint;
      const M = this.totalMass;

      switch (def.drive) {
        case 'servo': {
          const target = drive * def.swing;
          j.setMotorSpeed(U.clamp(def.gain * (target - j.getJointAngle()), -def.speed, def.speed));
          j.setMaxMotorTorque(scaled(def.torquePerKg, def.torqueMax, M) * (any ? 1 : def.holdRatio));
          break;
        }
        case 'spin': {
          const torque = scaled(def.torquePerKg, def.torqueMax, M);
          j.setMotorSpeed(-drive * def.speed);
          j.setMaxMotorTorque(any ? torque : torque * def.idleRatio);
          break;
        }
        case 'piston':
          if (any) {
            j.setMotorSpeed(def.extendSpeed);
            j.setMaxMotorForce(scaled(def.forcePerKg, def.forceMax, M));
          } else {
            j.setMotorSpeed(-def.retractSpeed);
            j.setMaxMotorForce(scaled(def.retractForcePerKg, def.forceMax, M));
          }
          if (rising) this.pushEffect('piston', inst);
          break;
        case 'thrust':
          this.driveThruster(inst, any, dt);
          break;
        case 'grab':
          if (rising) {
            inst.grip.closed = !inst.grip.closed;
            if (!inst.grip.closed) this.releaseGrip(inst);
            this.pushEffect(inst.grip.closed ? 'clawClose' : 'clawOpen', inst);
          }
          inst.active = inst.grip.closed;
          break;
        default:
          break;
      }
    }

    driveThruster(inst, wantFire, dt) {
      const def = inst.def;
      if (inst.locked && inst.fuel >= def.lockoutFuel) inst.locked = false;
      const firing = wantFire && !inst.locked && inst.fuel > 0;
      inst.active = firing;
      if (!firing) {
        inst.fuel = Math.min(def.fuel, inst.fuel + def.regen * dt);
        return;
      }
      inst.fuel -= dt;
      if (inst.fuel <= 0) { inst.fuel = 0; inst.locked = true; }
      const thrust = scaled(def.accel, def.thrustMax, this.totalMass);
      const back = inst.body.getWorldVector(V(-1, 0));
      inst.body.applyForceToCenter(V(back.x * thrust, back.y * thrust), true);
    }

    pushEffect(type, inst) {
      const p = inst.body.getWorldCenter();
      this.sim.effects.push({ type, x: p.x, y: p.y, playerIndex: this.playerIndex, color: this.color });
    }

    releaseGrip(inst) {
      if (inst.grip && inst.grip.joint) {
        this.sim.destroyJoint(inst.grip.joint);
        inst.grip.joint = null;
      }
    }

    tryGrab(inst) {
      for (let ce = inst.body.getContactList(); ce; ce = ce.next) {
        const c = ce.contact;
        if (!c.isTouching() || c.getFixtureA().isSensor() || c.getFixtureB().isSensor()) continue;
        const oud = ce.other.getUserData();
        if (oud && oud.inst && oud.inst.rig === this) continue;
        const wm = c.getWorldManifold(null);
        const p = wm && wm.points && wm.points[0] ? wm.points[0] : inst.body.getWorldCenter();
        const joint = new globalThis.planck.WeldJoint({}, inst.body, ce.other, p);
        inst.grip.joint = this.sim.world.createJoint(joint);
        this.pushEffect('grab', inst);
        return;
      }
    }

    updateGrip(inst, dt) {
      const g = inst.grip;
      g.cooldown -= dt;
      if (g.joint && g.joint.__dead) g.joint = null;
      if (g.closed && !g.joint && g.cooldown <= 0) {
        this.tryGrab(inst);
        return;
      }
      if (!g.joint) return;
      const impulse = g.joint.getReactionForce(1).length();
      if (impulse / this.totalMass > inst.def.grabDv * C.breakMultiplier) {
        this.releaseGrip(inst);
        g.cooldown = inst.def.regrabDelay;
      }
    }

    postStep(dt) {
      if (!this.alive) return;
      const cp = this.core.body.getPosition();
      if (!Number.isFinite(cp.x) || !Number.isFinite(cp.y)) { this.corrupt = true; return; }

      this.breakCooldown -= dt;
      let worst = null, worstStress = 1;
      const jointScale = this.hazardTouch ? C.hitScale.hazardJoint : 1;
      this.hazardTouch = false;
      this.insts.forEach((inst) => {
        if (inst.grip) this.updateGrip(inst, dt);
        const hit = inst.hitImpulse;
        inst.hitImpulse = 0;
        if (!inst.joint) return;
        const stress = Math.max(this.jointStress(inst) * jointScale, this.hitStress(inst, hit));
        inst.stress = Math.max(stress, inst.stress - C.stressDecayPerSec * dt);
        const breakable = this.sim.time - inst.spawnTime > C.breakGraceSeconds && this.breakCooldown <= 0;
        if (breakable && stress > worstStress) { worst = inst; worstStress = stress; }
      });
      if (worst) {
        this.detach(worst);
        this.breakCooldown = C.breakCooldownSeconds;
      }
    }

    /** 被直接打中的零件：衝量 ÷ 零件自身質量 = 它瞬間被打出的速度變化。 */
    hitStress(inst, impulse) {
      if (impulse <= 0) return 0;
      return impulse / (inst.body.getMass() * inst.def.hitDv * C.breakMultiplier);
    }

    /**
     * 關節衝量 ≈ 沒被撞的那一側質量 × 被迫改變的速度，所以除以較重一側的質量就得到「等效速度變化」。
     * 活塞沿軸向的衝量來自自己的馬達與行程止擋（彈簧本來就該吸收），只計側向分量。
     */
    jointStress(inst) {
      const def = inst.def;
      const j = inst.joint;
      const scale = inst.breakMass * def.breakDv * C.breakMultiplier;
      const impulse = j.getReactionForce(1);
      let linear = impulse.length();
      if (def.joint === 'prismatic') {
        const axis = j.getBodyA().getWorldVector(j.getLocalAxisA());
        linear = Math.abs(impulse.x * -axis.y + impulse.y * axis.x);
      }
      const angular = Math.abs(j.getReactionTorque(1)) / def.lever;
      return Math.max(linear, angular) / scale;
    }

    detach(inst) {
      const sim = this.sim;
      sim.destroyJoint(inst.joint);
      inst.joint = null;
      const parent = inst.parent;
      parent.children = parent.children.filter((c) => c !== inst);
      parent.node.children[inst.socket] = null;
      inst.parent = null;

      const sub = Rig.subtree(inst);
      const subSet = new Set(sub);
      this.insts = this.insts.filter((i) => !subSet.has(i));
      Rig.makeDebris(sim, inst, sub, this.playerIndex);
      this.recomputeMass();
      this.breakEvents++;
      const p = inst.body.getWorldCenter();
      sim.effects.push({ type: 'break', x: p.x, y: p.y, color: this.color, playerIndex: this.playerIndex });
    }

    static makeDebris(sim, root, insts, formerOwner) {
      const cluster = sim.addDebrisCluster(root, insts, formerOwner);
      insts.forEach((inst) => {
        if (inst.grip) {
          if (inst.grip.joint) sim.destroyJoint(inst.grip.joint);
          inst.grip.joint = null;
          inst.grip.closed = false;
        }
        inst.rig = null;
        inst.cluster = cluster;
        inst.active = false;
        inst.stress = 0;
        for (let f = inst.body.getFixtureList(); f; f = f.getNext()) f.setFilterGroupIndex(cluster.group);
        if (inst.joint && inst.def.joint !== 'weld') inst.joint.enableMotor(false);
        inst.body.getUserData().debris = true;
      });
      return cluster;
    }

    /** 規格 3.4：撿起殘骸，接到離它最近的空插槽，沒有綁定的話自動給一顆最少用的鍵。 */
    attachFragment(cluster) {
      const count = PO.Blueprint.countParts(this.blueprint) + PO.Blueprint.countParts(cluster.node);
      if (count > C.maxParts) return 'full';
      const target = cluster.root.body.getWorldCenter();
      let best = null, bestD = Infinity;
      this.insts.forEach((inst) => {
        inst.def.sockets.forEach((s, i) => {
          if (inst.node.children[i]) return;
          const p = inst.body.getWorldPoint(V(s.x, s.y));
          const d = (p.x - target.x) ** 2 + (p.y - target.y) ** 2;
          if (d < bestD) { bestD = d; best = { inst, socket: i }; }
        });
      });
      if (!best) return 'nosocket';

      const node = cluster.node;
      this.sim.destroyCluster(cluster);
      PO.Blueprint.markFree(node);
      if (PO.isActuated(node.type) && !PO.Blueprint.hasBinding(node)) {
        node.bind[PO.Blueprint.leastUsedKey(this.blueprint)] = 1;
      }
      best.inst.node.children[best.socket] = node;
      const inst = this.spawnChild(best.inst, best.socket, node, false);
      this.recomputeMass();
      this.pushEffect('attach', inst);
      return 'ok';
    }

    destroy() {
      if (!this.alive) return;
      this.alive = false;
      this.insts.forEach((inst) => {
        this.releaseGrip(inst);
        this.sim.destroyBody(inst.body);
      });
      this.insts = [];
      const idx = this.sim.rigs.indexOf(this);
      if (idx >= 0) this.sim.rigs.splice(idx, 1);
    }

    corePosition() {
      return this.core.body.getPosition();
    }
  }

  PO.Rig = Rig;
})();
