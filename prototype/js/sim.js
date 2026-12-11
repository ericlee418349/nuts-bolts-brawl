/*
 * 物理模擬容器：一個 planck World + 遊戲層需要的登記表（重播用外觀描述、殘骸群、效果事件）。
 * 每個場地（組裝沙盒、各比賽場地）各自擁有一個 Sim。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const C = PO.CONFIG;
  const V = (x, y) => globalThis.planck.Vec2(x, y);
  const DEBRIS_GROUP_BASE = 100;
  const DEBRIS_GROUP_SPAN = 20000;

  class Sim {
    constructor({ gravity = C.gravity } = {}) {
      this.world = new globalThis.planck.World({ gravity: V(0, -gravity) });
      this.time = 0;
      this.rigs = [];
      this.debris = [];
      this.effects = [];
      this.registry = new Map();
      this.nextRid = 1;
      this.nextClusterId = 1;
      this.preStepHooks = [];
      this.recorder = null;
      this.ballLastTouch = -1;
      this.killY = -Infinity;
      this.world.on('pre-solve', (c) => this.onPreSolve(c));
      this.world.on('post-solve', (c, imp) => this.onPostSolve(c, imp));
    }

    addStaticBox(cx, cy, hw, hh, ud = {}, angle = 0) {
      const body = this.world.createBody({ type: 'static', position: V(cx, cy), angle });
      body.createFixture(globalThis.planck.Box(hw, hh), { friction: ud.friction ?? 0.9, userData: ud });
      body.setUserData({ kind: 'ground', ...ud });
      this.register(body);
      return body;
    }

    addStaticPolygon(points, ud = {}) {
      const body = this.world.createBody({ type: 'static', position: V(0, 0) });
      body.createFixture(globalThis.planck.Polygon(points.map(([x, y]) => V(x, y))), { friction: ud.friction ?? 0.9, userData: ud });
      body.setUserData({ kind: 'ground', ...ud });
      this.register(body);
      return body;
    }

    /** 登記外觀描述，重播時用 rid 找回形狀。換過 fixture 的剛體要重新登記拿新 rid。 */
    register(body) {
      const ud = body.getUserData() || {};
      ud.rid = this.nextRid++;
      body.setUserData(ud);
      this.registry.set(ud.rid, {
        shapes: Sim.describeShapes(body),
        kind: ud.kind,
        color: ud.color,
        partType: ud.partType,
      });
      return ud.rid;
    }

    static describeShapes(body) {
      const shapes = [];
      for (let f = body.getFixtureList(); f; f = f.getNext()) {
        if (f.isSensor() && !(f.getUserData() && f.getUserData().visual)) continue; // 純外觀的 sensor 照樣畫
        const s = f.getShape();
        if (s.getType() === 'circle') {
          const c = s.getCenter();
          shapes.push({ circle: [c.x, c.y, s.getRadius()] });
        } else if (s.getType() === 'polygon') {
          shapes.push({ poly: s.m_vertices.slice(0, s.m_count).map((v) => [v.x, v.y]) });
        }
      }
      return shapes;
    }

    static bodyMinY(body) {
      let minY = Infinity;
      const xf = body.getTransform();
      for (let f = body.getFixtureList(); f; f = f.getNext()) {
        const s = f.getShape();
        if (s.getType() === 'circle') {
          const c = body.getWorldPoint(s.getCenter());
          minY = Math.min(minY, c.y - s.getRadius());
        } else {
          for (let i = 0; i < s.m_count; i++) {
            const v = s.m_vertices[i];
            minY = Math.min(minY, xf.p.y + xf.q.s * v.x + xf.q.c * v.y);
          }
        }
      }
      return minY;
    }

    destroyBody(body) {
      for (let je = body.getJointList(); je; je = je.next) je.joint.__dead = true;
      this.world.destroyBody(body);
    }

    destroyJoint(joint) {
      if (!joint || joint.__dead) return;
      joint.__dead = true;
      this.world.destroyJoint(joint);
    }

    /** 撞擊傷害只算「被別人、機關、球或殘骸打中」，碰地板（靜態物件）不算，所以跳躍落地不會斷。倍率見 CONFIG.hitScale。 */
    static recordHit(me, other, impulse) {
      const ud = me.getUserData();
      if (!ud || !ud.inst || !ud.inst.rig) return;
      const otherBody = other.getBody();
      if (otherBody.isStatic()) return;
      const k = C.hitScale;
      if (otherBody.isKinematic()) {
        ud.inst.hitImpulse += impulse * k.hazard;
        ud.inst.rig.hazardTouch = true;
        return;
      }
      const attacker = other.getUserData();
      const inst = attacker && attacker.inst;
      let scale = 1;
      if (inst && inst.rig) scale = k.rig * (inst.def.damage || 1);
      else if (inst && inst.cluster) scale = inst.cluster.formerOwner === ud.inst.rig.playerIndex ? k.ownDebris : k.debris;
      else if (attacker && attacker.kind === 'ball') scale = k.ball;
      ud.inst.hitImpulse += impulse * scale;
    }

    /**
     * 精彩片段只算跟玩家有關的撞擊：被別台機體打到算全額，殘骸與球算一半，
     * 地形與機關（擺錘、推板）不算，否則鏡頭會選到「機關撞機體」或普通落地。
     * 機關打斷零件仍會透過斷肢次數計分。
     */
    static highlightWeight(rig, otherFixture) {
      const body = otherFixture.getBody();
      if (body.isStatic() || body.isKinematic()) return 0;
      const other = Sim.ownerRig(otherFixture);
      if (other) return other === rig ? 0 : 1;
      return 0.5;
    }

    static ownerRig(fixture) {
      const ud = fixture.getUserData();
      const rig = ud && ud.inst && ud.inst.rig;
      return rig && rig.playerIndex >= 0 ? rig : null;
    }

    onPreSolve(contact) {
      const ua = contact.getFixtureA().getUserData();
      const ub = contact.getFixtureB().getUserData();
      if (ua && ua.conveyor) contact.setTangentSpeed(ua.conveyor);
      else if (ub && ub.conveyor) contact.setTangentSpeed(-ub.conveyor);
    }

    onPostSolve(contact, impulse) {
      const fa = contact.getFixtureA(), fb = contact.getFixtureB();
      const n = impulse.normalImpulses;
      const t = impulse.tangentImpulses;
      const imp = Math.max(n[0] || 0, n[1] || 0);
      const total = (n[0] || 0) + (n[1] || 0) + Math.abs(t[0] || 0) + Math.abs(t[1] || 0);
      Sim.recordHit(fa, fb, total);
      Sim.recordHit(fb, fa, total);
      const ra = Sim.ownerRig(fa), rb = Sim.ownerRig(fb);
      if (ra) ra.impactAccum = Math.max(ra.impactAccum, imp * Sim.highlightWeight(ra, fb));
      if (rb) rb.impactAccum = Math.max(rb.impactAccum, imp * Sim.highlightWeight(rb, fa));
      if (ra && rb && ra !== rb && imp > C.attackImpulseMin) {
        ra.lastHit = { by: rb.playerIndex, time: this.time };
        rb.lastHit = { by: ra.playerIndex, time: this.time };
      }
      const ua = fa.getUserData(), ub = fb.getUserData();
      if (ua && ua.kind === 'ball' && rb) this.ballLastTouch = rb.playerIndex;
      if (ub && ub.kind === 'ball' && ra) this.ballLastTouch = ra.playerIndex;
    }

    addDebrisCluster(root, insts, formerOwner) {
      const id = this.nextClusterId++;
      const cluster = {
        id,
        group: -(DEBRIS_GROUP_BASE + (id % DEBRIS_GROUP_SPAN)),
        root, insts, node: root.node, born: this.time, formerOwner,
      };
      this.debris.push(cluster);
      while (this.debris.length > C.maxDebrisClusters) this.destroyCluster(this.debris[0]);
      return cluster;
    }

    destroyCluster(cluster) {
      const idx = this.debris.indexOf(cluster);
      if (idx >= 0) this.debris.splice(idx, 1);
      cluster.insts.forEach((inst) => {
        if (inst.grip && inst.grip.joint) this.destroyJoint(inst.grip.joint);
        this.destroyBody(inst.body);
        inst.body = null;
      });
    }

    findNearestCluster(pos, radius) {
      let best = null, bestD = radius * radius;
      for (const cluster of this.debris) {
        for (const inst of cluster.insts) {
          const p = inst.body.getWorldCenter();
          const d = (p.x - pos.x) ** 2 + (p.y - pos.y) ** 2;
          if (d < bestD) { bestD = d; best = cluster; }
        }
      }
      return best;
    }

    step(dt) {
      for (const hook of this.preStepHooks) hook(this.time, dt);
      for (const rig of this.rigs) rig.applyControls(dt);
      this.world.step(dt, C.velocityIterations, C.positionIterations);
      this.time += dt;
      for (const rig of this.rigs.slice()) rig.postStep(dt);
      this.clampVelocities();
      this.cleanupDebris();
      if (this.recorder) this.recorder.tick(this);
    }

    clampVelocities() {
      const maxV = C.maxLinearSpeed, maxW = C.maxAngularSpeed;
      for (let b = this.world.getBodyList(); b; b = b.getNext()) {
        if (!b.isDynamic()) continue;
        const v = b.getLinearVelocity();
        const speed = Math.hypot(v.x, v.y);
        if (speed > maxV) b.setLinearVelocity(V(v.x * maxV / speed, v.y * maxV / speed));
        const w = b.getAngularVelocity();
        if (Math.abs(w) > maxW) b.setAngularVelocity(Math.sign(w) * maxW);
      }
    }

    cleanupDebris() {
      for (const cluster of this.debris.slice()) {
        const p = cluster.root.body.getPosition();
        if (p.y < this.killY || !Number.isFinite(p.x) || !Number.isFinite(p.y)) this.destroyCluster(cluster);
      }
    }

    drainEffects() {
      const fx = this.effects;
      this.effects = [];
      return fx;
    }
  }

  PO.Sim = Sim;
})();
