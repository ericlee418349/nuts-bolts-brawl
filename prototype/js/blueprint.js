/*
 * 藍圖：以核心為根的樹狀 JSON 結構（規格 5.1）。
 * node = { type, bind:[4 個按鍵的極性 0 / 1 / -1], children:[每個插槽一個 node 或 null], free }
 * free = 撿來的零件，拆掉不退點數。
 */
var PO = (globalThis.PO = globalThis.PO || {});

PO.Blueprint = {
  createNode(type) {
    return {
      type,
      bind: new Array(PO.ACTION_COUNT).fill(0),
      children: new Array(PO.PARTS[type].sockets.length).fill(null),
      free: false,
    };
  },

  createCore() {
    return PO.Blueprint.createNode('core');
  },

  clone(node) {
    return JSON.parse(JSON.stringify(node));
  },

  forEach(node, fn) {
    fn(node);
    node.children.forEach((c) => c && PO.Blueprint.forEach(c, fn));
  },

  countParts(node) {
    let n = 0;
    PO.Blueprint.forEach(node, (x) => { if (x.type !== 'core') n++; });
    return n;
  },

  refundValue(node) {
    let v = 0;
    PO.Blueprint.forEach(node, (x) => { if (x.type !== 'core' && !x.free) v += PO.PARTS[x.type].cost; });
    return v;
  },

  markFree(node) {
    PO.Blueprint.forEach(node, (x) => { x.free = true; });
  },

  /** 深度優先列出所有插槽，讓游標沿著樹的結構移動。 */
  listSlots(root) {
    const slots = [];
    const walk = (node, depth) => {
      node.children.forEach((child, socket) => {
        slots.push({ parent: node, socket, depth });
        if (child) walk(child, depth + 1);
      });
    };
    walk(root, 0);
    return slots;
  },

  /** 換零件時保留子樹中仍然對得上插槽的部分，其餘回傳以便退點。 */
  replaceType(oldNode, newType) {
    const fresh = PO.Blueprint.createNode(newType);
    fresh.bind = oldNode.bind.slice();
    if (!PO.isActuated(newType)) fresh.bind.fill(0);
    if (!PO.PARTS[newType].polar) fresh.bind = fresh.bind.map((b) => (b ? 1 : 0));
    const dropped = [];
    oldNode.children.forEach((child, i) => {
      if (!child) return;
      if (i < fresh.children.length) fresh.children[i] = child;
      else dropped.push(child);
    });
    return { node: fresh, dropped };
  },

  cycleBinding(node, key) {
    const def = PO.PARTS[node.type];
    if (!def.drive) return;
    const cur = node.bind[key];
    node.bind[key] = def.polar ? (cur === 0 ? 1 : cur === 1 ? -1 : 0) : (cur ? 0 : 1);
  },

  leastUsedKey(root) {
    const counts = new Array(PO.ACTION_COUNT).fill(0);
    PO.Blueprint.forEach(root, (n) => n.bind.forEach((b, k) => { if (b) counts[k]++; }));
    return counts.indexOf(Math.min(...counts));
  },

  hasBinding(node) {
    return node.bind.some((b) => b !== 0);
  },

  toJSON(root) {
    return JSON.stringify(root);
  },
};
