// JSPI (`WebAssembly.Suspending` / `WebAssembly.promising`) + cooperative fiber scheduler host imports.
export function hasWebAssemblyJspi() {
  return typeof WebAssembly !== "undefined" &&
    typeof WebAssembly.Suspending === "function" && typeof WebAssembly.promising === "function";
}

export function createSalFiberEnv(getExports) {
  const jspi = hasWebAssemblyJspi();
  const wrapSuspending = (target) => (jspi ? new WebAssembly.Suspending(target) : target);
  const wrapPromising = (target) =>
    jspi ? WebAssembly.promising(target) : (...args) => Promise.resolve(target(...args));
  let nextScope = 1n, nextFiber = 1n, nextChannel = 1n, activeFiber = 0n, nextReceiveToken = 1n;
  const scopes = new Map(), channels = new Map(), parked = new Map(), cancelledScopes = new Set(), receiveSlots = new Map();
  const wakeChannel = (ch) => { while (ch.waiters.length) ch.waiters.shift()(); };
  const makeChannel = (capacity) => {
    const id = nextChannel++;
    channels.set(id, {
      capacity: Math.max(0, Number(capacity)), queue: [], waiters: [], closed: false, senderCount: 1, recvCount: 0,
    });
    return id;
  };
  const canSendNow = (ch) =>
    ch.queue.length < ch.capacity || (ch.capacity === 0 && ch.recvCount > 0 && ch.queue.length === 0);
  const env = {
    sched_init: () => {},
    sched_shutdown: () => {},
    scope_enter: () => { const id = nextScope++; scopes.set(id, []); return id; },
    scope_cancel: (id) => { cancelledScopes.add(id); },
    scope_exit: wrapSuspending(async (id) => {
      const tasks = scopes.get(id) ?? [];
      scopes.delete(id);
      await Promise.all(tasks);
      cancelledScopes.delete(id);
      return 0n;
    }),
    fiber_spawn: (scopeId, fiberId, envPointer) => {
      const taskId = nextFiber++, raw = getExports(), tasks = scopes.get(scopeId);
      const promise = Promise.resolve().then(() => wrapPromising(raw.sal_fiber_run)(fiberId, scopeId, envPointer));
      if (tasks) tasks.push(promise);
      return taskId;
    },
    fiber_yield: wrapSuspending(() => new Promise((resolve) => queueMicrotask(resolve))),
    fiber_sleep_ms: wrapSuspending((ms) => new Promise((r) => setTimeout(() => r(0n), Math.max(0, Number(ms))))),
    fiber_is_cancelled: () => (cancelledScopes.size > 0 ? 1n : 0n),
    fiber_current: () => activeFiber,
    fiber_park: wrapSuspending(() => new Promise((resolve) => parked.set(activeFiber, resolve))),
    fiber_wake: (id) => { const wake = parked.get(id); if (wake) { parked.delete(id); wake(); } },
    fiber_clock_us: () => BigInt(Math.round(performance.now() * 1000)),
    chan_new: makeChannel,
    chan_new_plain: makeChannel,
    chan_send: wrapSuspending(async (id, value) => {
      const ch = channels.get(id);
      if (!ch) return 0n;
      while (!canSendNow(ch) && !ch.closed) await new Promise((r) => ch.waiters.push(r));
      if (ch.closed) return 0n;
      ch.queue.push(value); wakeChannel(ch);
      return 1n;
    }),
    chan_recv: wrapSuspending(async (id) => {
      const ch = channels.get(id);
      if (!ch) return 0n;
      if (ch.queue.length === 0 && !ch.closed) {
        ch.recvCount += 1; wakeChannel(ch);
        try { while (ch.queue.length === 0 && !ch.closed) await new Promise((r) => ch.waiters.push(r)); }
        finally { ch.recvCount -= 1; }
      }
      if (ch.queue.length === 0) return 0n;
      const token = nextReceiveToken++; receiveSlots.set(token, ch.queue.shift()); wakeChannel(ch);
      return token;
    }),
    chan_last_value: (token) => { const value = receiveSlots.get(token) ?? 0n; receiveSlots.delete(token); return value; },
    chan_close_sender: (id) => {
      const ch = channels.get(id);
      if (!ch) return;
      ch.senderCount -= 1;
      if (ch.senderCount <= 0) { ch.closed = true; wakeChannel(ch); }
    },
    chan_close_receiver: (id) => { const ch = channels.get(id); if (ch) { ch.closed = true; wakeChannel(ch); } },
    chan_clone_sender: (id) => { const ch = channels.get(id); if (ch) ch.senderCount += 1; return id; },
    chan_drop: (id) => { channels.delete(id); },
    select_wait: wrapSuspending(async (armsPointer, count) => {
      const total = Number(count);
      if (total <= 0) return -1n;
      while (true) {
        const words = new BigInt64Array(getExports().memory.buffer, armsPointer, total * 8);
        let timed = -1, minDelay = Infinity;
        const watched = [], recvWatched = [];
        for (let i = 0; i < total; i++) {
          const base = i * 8, kind = Number(words[base]);
          if (kind === 3) { if (cancelledScopes.size > 0) return BigInt(i); continue; }
          if (kind === 2) { const d = Math.max(0, Number(words[base + 2])); if (d < minDelay) { minDelay = d; timed = i; } continue; }
          const ch = channels.get(words[base + 1]);
          if (kind === 0) {
            if (!ch) { words[base + 3] = 0n; return BigInt(i); }
            if (ch.queue.length > 0) { const v = ch.queue.shift(); words[base + 2] = v; words[base + 3] = 1n; wakeChannel(ch); return BigInt(i); }
            if (ch.closed) { words[base + 3] = 0n; return BigInt(i); }
            watched.push(ch); recvWatched.push(ch);
          } else if (kind === 1) {
            if (!ch || ch.closed) { words[base + 3] = 0n; return BigInt(i); }
            if (canSendNow(ch)) { ch.queue.push(words[base + 2]); words[base + 3] = 1n; wakeChannel(ch); return BigInt(i); }
            watched.push(ch);
          }
        }
        if (timed >= 0 && minDelay <= 0) return BigInt(timed);
        if (watched.length === 0) { if (timed >= 0) { await new Promise((r) => setTimeout(r, minDelay)); return BigInt(timed); } return -1n; }
        const hit = await new Promise((resolve) => {
          let done = false, timer = null;
          const onCh = () => finish(-1);
          const finish = (res) => { if (done) return; done = true; if (timer !== null) clearTimeout(timer); for (const c of recvWatched) c.recvCount -= 1; for (const c of watched) { const p = c.waiters.indexOf(onCh); if (p >= 0) c.waiters.splice(p, 1); } resolve(res); };
          for (const c of recvWatched) { c.recvCount += 1; wakeChannel(c); }
          for (const c of watched) c.waiters.push(onCh);
          if (timed >= 0) timer = setTimeout(() => finish(timed), minDelay);
        });
        if (hit >= 0) return BigInt(hit);
      }
    }),
  };
  return { hasJspi: jspi, wrapSuspending, wrapPromising, env };
}
