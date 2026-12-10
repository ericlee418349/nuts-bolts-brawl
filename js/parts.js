/*
 * 零件定義。每個零件的局部座標：原點 = 掛載點，+x = 插槽朝外方向。
 * 斷肢有兩條路（任一超過就斷，都用 m/s 為單位的「等效速度變化」）：
 *   breakDv：關節衝量 ÷ 較重一側質量（重摔、被機關夾住）。
 *   hitDv  ：被對手或機關直接打中的衝量 ÷ 零件自身質量（互打的主要來源；碰地板不算）。
 * 用衝量而非力，是因為剛體解算器的碰撞力會隨步長暴衝，衝量才與步長無關。
 */
var PO = (globalThis.PO = globalThis.PO || {});

(function () {
  const DEG = Math.PI / 180;
  const coreRadius = PO.CONFIG.core.radius;

  PO.PART_ORDER = ['arm', 'wheel', 'piston', 'thruster', 'paddle', 'claw', 'spinner', 'anchor'];

  PO.PARTS = {
    core: {
      name: '核心', short: '核',
      sockets: [0, 45, 90, 135, 180, 225, 270, 315].map((d) => ({
        x: coreRadius * Math.cos(d * DEG),
        y: coreRadius * Math.sin(d * DEG),
        a: d * DEG,
      })),
    },

    arm: {
      name: '關節臂', short: '臂', cost: 1,
      blurb: '馬達擺動：撐地、爬行、拍人',
      joint: 'revolute', drive: 'servo', polar: true, offset: 0,
      shapes: [{ box: [0.5, 0.11, 0.5, 0] }], density: 2.5, friction: 0.8,
      limit: 1.75, swing: 1.4, speed: 9, gain: 10,
      torquePerKg: 14, torqueMax: 320, holdRatio: 1,
      breakDv: 16, hitDv: 12, damage: 1.4, lever: 1,
      sockets: [{ x: 1, y: 0, a: 0 }],
    },

    wheel: {
      name: '動力輪', short: '輪', cost: 1,
      blurb: '持續轉動：地面加速、爬坡',
      joint: 'revolute', drive: 'spin', polar: true, offset: 0.47,
      shapes: [{ circle: [0, 0, 0.42] }], density: 1.2, friction: 1.4,
      speed: 18, torquePerKg: 4, torqueMax: 140, idleRatio: 0.02,
      breakDv: 16, hitDv: 17, damage: 1, lever: 0.5,
      sockets: [],
    },

    piston: {
      name: '彈簧活塞', short: '塞', cost: 1,
      blurb: '瞬間伸長：彈跳、把人彈飛',
      joint: 'prismatic', drive: 'piston', polar: false, offset: 0,
      shapes: [{ box: [0.3, 0.09, 0.35, 0] }, { box: [0.08, 0.3, 0.68, 0] }], density: 3, friction: 0.8,
      stroke: 0.9, extendSpeed: 14, forcePerKg: 70, forceMax: 1600,
      retractSpeed: 3, retractForcePerKg: 20,
      breakDv: 16, hitDv: 18, damage: 2.2, lever: 0.8,
      sockets: [{ x: 0.76, y: 0, a: 0 }],
    },

    thruster: {
      name: '噴射器', short: '噴', cost: 2,
      blurb: '反向推力（有燃料）：滑翔、衝刺',
      joint: 'weld', drive: 'thrust', polar: false, offset: 0,
      shapes: [{ box: [0.22, 0.17, 0.22, 0] }], density: 3, friction: 0.5,
      accel: 22, thrustMax: 700, fuel: 1.6, regen: 0.7, lockoutFuel: 0.3,
      breakDv: 15, hitDv: 10, damage: 1, lever: 0.5,
      sockets: [],
    },

    paddle: {
      name: '重型槳', short: '槳', cost: 2,
      blurb: '重又長的揮擊：把人打飛',
      joint: 'revolute', drive: 'servo', polar: true, offset: 0,
      shapes: [{ box: [0.65, 0.1, 0.65, 0] }, { box: [0.28, 0.34, 1.5, 0] }], density: 2.6, friction: 0.6,
      limit: 2.3, swing: 2.1, speed: 16, gain: 14,
      torquePerKg: 26, torqueMax: 700, holdRatio: 0.35,
      breakDv: 18, hitDv: 22, damage: 2.5, lever: 1.4,
      sockets: [{ x: 1.78, y: 0, a: 0 }],
    },

    claw: {
      name: '抓取爪', short: '爪', cost: 2,
      blurb: '按一下抓、再按放：抓地、抓人',
      joint: 'weld', drive: 'grab', polar: false, offset: 0,
      shapes: [{ box: [0.12, 0.3, 0.12, 0] }, { box: [0.22, 0.06, 0.42, 0.24] }, { box: [0.22, 0.06, 0.42, -0.24] }],
      density: 3, friction: 1.2,
      grabDv: 16, regrabDelay: 0.5,
      breakDv: 15, hitDv: 12, damage: 1, lever: 0.6,
      sockets: [],
    },

    spinner: {
      name: '旋轉刀', short: '刀', cost: 2,
      blurb: '高速旋轉：大範圍掃蕩',
      joint: 'revolute', drive: 'spin', polar: true, offset: 0.8,
      shapes: [{ box: [0.75, 0.09, 0, 0] }], density: 4, friction: 0.4,
      speed: 26, torquePerKg: 12, torqueMax: 300, idleRatio: 0.05,
      breakDv: 18, hitDv: 22, damage: 3, lever: 0.6,
      sockets: [],
    },

    anchor: {
      name: '配重塊', short: '重', cost: 1,
      blurb: '無動力：壓重心防翻、當分岔接頭',
      joint: 'weld', drive: null, polar: false, offset: 0,
      shapes: [{ box: [0.32, 0.32, 0.32, 0] }], density: 5, friction: 0.8,
      breakDv: 22, hitDv: 28, damage: 1.2, lever: 0.6,
      sockets: [
        { x: 0.64, y: 0, a: 0 },
        { x: 0.32, y: 0.32, a: 90 * DEG },
        { x: 0.32, y: -0.32, a: -90 * DEG },
      ],
    },
  };

  PO.isActuated = (type) => !!(PO.PARTS[type] && PO.PARTS[type].drive);
})();
