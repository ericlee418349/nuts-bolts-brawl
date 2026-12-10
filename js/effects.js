/* 物理事件 → 音效、粒子、震動、Hitstop。粒子使用世界座標。 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const PARTICLE_GRAVITY = 18;
  const SPARK_COLORS = ['#ffd23f', '#ff8a1f', '#ffffff'];

  const Effects = {
    burst(list, x, y, colors, count, speed, size = 0.12, life = 0.6) {
      for (let i = 0; i < count; i++) {
        const a = Math.random() * Math.PI * 2;
        const v = speed * (0.3 + Math.random() * 0.7);
        const max = life * (0.5 + Math.random() * 0.5);
        list.push({
          x, y, vx: Math.cos(a) * v, vy: Math.sin(a) * v + speed * 0.3,
          life: max, max, size: size * (0.6 + Math.random() * 0.8),
          color: colors[i % colors.length],
        });
      }
    },

    updateParticles(list, dt) {
      for (let i = list.length - 1; i >= 0; i--) {
        const p = list[i];
        p.life -= dt;
        if (p.life <= 0) { list.splice(i, 1); continue; }
        p.vy -= PARTICLE_GRAVITY * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
      }
    },

    /** hooks: { particles, onBreak, onGoal, onBanner } */
    consume(fxList, hooks) {
      const list = hooks.particles;
      fxList.forEach((fx) => {
        switch (fx.type) {
          case 'break':
            PO.sfx.snap();
            Effects.burst(list, fx.x, fx.y, [...SPARK_COLORS, fx.color], 24, 10);
            if (hooks.onBreak) hooks.onBreak(fx);
            break;
          case 'attach':
            PO.sfx.pop();
            Effects.burst(list, fx.x, fx.y, ['#ffffff', fx.color], 14, 4, 0.15);
            break;
          case 'piston':
            PO.sfx.boing();
            break;
          case 'jump':
            PO.sfx.jump();
            Effects.burst(list, fx.x, fx.y - 0.5, ['#e8e2d0', '#c9c2ad'], 6, 2.5, 0.18, 0.35);
            break;
          case 'clawClose':
          case 'clawOpen':
            PO.sfx.clack();
            break;
          case 'grab':
            PO.sfx.grab();
            Effects.burst(list, fx.x, fx.y, ['#ffffff'], 6, 2, 0.1, 0.3);
            break;
          case 'goal':
            if (hooks.onGoal) hooks.onGoal(fx);
            break;
          case 'banner':
            if (hooks.onBanner) hooks.onBanner(fx);
            break;
          default:
            break;
        }
      });
    },
  };

  PO.Effects = Effects;
})();
