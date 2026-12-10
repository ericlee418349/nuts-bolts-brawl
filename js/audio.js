/* 規格 6 的音效：全部用 WebAudio 即時合成，不需要音檔。 */
var PO = (globalThis.PO = globalThis.PO || {});

PO.sfx = (function () {
  let ctx = null;
  let master = null;
  const MASTER_VOLUME = 0.45;

  function unlock() {
    if (ctx) {
      if (ctx.state === 'suspended') ctx.resume();
      return;
    }
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!AC) return;
    ctx = new AC();
    master = ctx.createGain();
    master.gain.value = MASTER_VOLUME;
    master.connect(ctx.destination);
  }

  function tone({ freq, freqEnd = freq, dur, type = 'sine', vol = 0.3, delay = 0 }) {
    if (!ctx) return;
    const t = ctx.currentTime + delay;
    const osc = ctx.createOscillator();
    const g = ctx.createGain();
    osc.type = type;
    osc.frequency.setValueAtTime(freq, t);
    osc.frequency.exponentialRampToValueAtTime(Math.max(20, freqEnd), t + dur);
    g.gain.setValueAtTime(vol, t);
    g.gain.exponentialRampToValueAtTime(0.0001, t + dur);
    osc.connect(g).connect(master);
    osc.start(t);
    osc.stop(t + dur + 0.02);
  }

  function noise({ dur, vol = 0.3, freq = 2000, q = 1, delay = 0 }) {
    if (!ctx) return;
    const t = ctx.currentTime + delay;
    const len = Math.max(1, Math.floor(ctx.sampleRate * dur));
    const buf = ctx.createBuffer(1, len, ctx.sampleRate);
    const data = buf.getChannelData(0);
    for (let i = 0; i < len; i++) data[i] = (Math.random() * 2 - 1) * (1 - i / len);
    const src = ctx.createBufferSource();
    src.buffer = buf;
    const filter = ctx.createBiquadFilter();
    filter.type = 'bandpass';
    filter.frequency.value = freq;
    filter.Q.value = q;
    const g = ctx.createGain();
    g.gain.value = vol;
    src.connect(filter).connect(g).connect(master);
    src.start(t);
  }

  return {
    unlock,
    pop() {
      tone({ freq: 380, freqEnd: 950, dur: 0.08, vol: 0.35 });
      tone({ freq: 950, freqEnd: 1500, dur: 0.05, vol: 0.18, delay: 0.03 });
    },
    snap() {
      noise({ dur: 0.14, vol: 0.55, freq: 3200, q: 0.8 });
      tone({ freq: 1900, freqEnd: 500, dur: 0.16, type: 'square', vol: 0.1 });
      tone({ freq: 2700, freqEnd: 2500, dur: 0.3, type: 'triangle', vol: 0.07, delay: 0.01 });
      tone({ freq: 220, freqEnd: 600, dur: 0.12, type: 'triangle', vol: 0.15, delay: 0.04 });
    },
    boing() { tone({ freq: 150, freqEnd: 520, dur: 0.16, type: 'triangle', vol: 0.22 }); },
    jump() { tone({ freq: 280, freqEnd: 560, dur: 0.09, vol: 0.1 }); },
    clack() { noise({ dur: 0.05, vol: 0.3, freq: 1500, q: 3 }); },
    grab() { tone({ freq: 700, freqEnd: 300, dur: 0.08, type: 'square', vol: 0.08 }); },
    fall() { tone({ freq: 700, freqEnd: 110, dur: 0.6, type: 'sawtooth', vol: 0.08 }); },
    error() { tone({ freq: 180, dur: 0.14, type: 'square', vol: 0.1 }); },
    tick() { tone({ freq: 1300, dur: 0.03, vol: 0.06 }); },
    beep(high) { tone({ freq: high ? 1046 : 523, dur: high ? 0.35 : 0.14, type: 'square', vol: 0.1 }); },
    vote() { tone({ freq: 660, freqEnd: 990, dur: 0.12, type: 'triangle', vol: 0.15 }); },
    goal() {
      [523, 659, 784, 1046].forEach((f, i) => tone({ freq: f, dur: 0.18, type: 'square', vol: 0.09, delay: i * 0.08 }));
    },
    fanfare() {
      [392, 523, 659, 784, 659, 784].forEach((f, i) => tone({ freq: f, dur: 0.22, type: 'triangle', vol: 0.14, delay: i * 0.12 }));
    },
  };
})();
