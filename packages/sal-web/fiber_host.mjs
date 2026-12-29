// Canonical JSPI (`WebAssembly.Suspending` / `WebAssembly.promising`) structured fiber host.
export function hasWebAssemblyJspi() {
  return typeof WebAssembly !== "undefined" && typeof WebAssembly.Suspending === "function" && typeof WebAssembly.promising === "function";
}

export function createSalFiberEnv(getExports, options = {}) {
  const jspi = hasWebAssemblyJspi(), allowDirectAsync = Boolean(options.allowDirectAsync);
  const requireJspiError = (name) => new Error(`SAL WebAssembly fiber operation '${name}' requires WebAssembly JSPI (WebAssembly.Suspending / WebAssembly.promising).`);
  let nextScope = 1n, nextFiber = 1n, nextChannel = 1n, nextReceiveToken = 1n, currentFiber = { id: 0n, scopeId: 0n };
  const scopes = new Map(), channels = new Map(), parked = new Map(), preWoken = new Set(), receiveSlots = new Map();
  const resumeAs = (fiber, p) => { p.then(() => { currentFiber = fiber; }, () => { currentFiber = fiber; }); return p; };
  const wrapRunner = (runner, name) => (jspi ? new WebAssembly.Suspending(runner) : allowDirectAsync ? runner : () => { throw requireJspiError(name); });
  const wrapSuspending = (target, name = "async") => wrapRunner((...args) => { const c = currentFiber; return resumeAs(c, Promise.resolve(target(...args))); }, name);
  const wrapFiber = (target, name) => wrapRunner((...args) => { const c = currentFiber; return resumeAs(c, Promise.resolve(target(c, ...args))); }, name);
  const wrapPromising = (target) => (jspi ? WebAssembly.promising(target) : (...args) => Promise.resolve(target(...args)));
  const scopeAncestry = (scopeId) => { const chain = []; for (let cur = scopeId; cur !== 0n;) { const sc = scopes.get(cur); if (!sc) break; chain.push(sc); cur = sc.parentScopeId; } return chain; };
  const isScopeCancelled = (scopeId) => scopeAncestry(scopeId).some((sc) => sc.cancelled);
  const cancelScopeTree = (scopeId) => { const sc = scopes.get(scopeId); if (!sc || sc.cancelled) return; sc.cancelled = true; for (const wake of [...sc.cancelWaiters]) wake(); sc.cancelWaiters.clear(); for (const childId of sc.children) cancelScopeTree(childId); };
  const cleanupScopeTree = (scopeId) => { const sc = scopes.get(scopeId); if (!sc) return; for (const childId of [...sc.children]) cleanupScopeTree(childId); if (sc.parentScopeId !== 0n) scopes.get(sc.parentScopeId)?.children.delete(scopeId); scopes.delete(scopeId); };
  const wakeChannel = (ch) => { while (ch.waiters.length) ch.waiters.shift()(); };
  const drainChannel = (ch) => { const drained = ch.queue.splice(0), release = getExports()?.sal_release; if (!ch.owned || drained.length === 0 || typeof release !== "function") return; for (const item of drained) { const h = Number(item); if (h !== 0) release(h); } };
  const makeChannel = (capacity, owned) => { const id = nextChannel++; channels.set(id, { capacity: Math.max(0, Number(capacity)), owned, queue: [], waiters: [], closed: false, senderCount: 1, recvCount: 0 }); return id; };
  const canSendNow = (ch) => ch.queue.length < ch.capacity || (ch.capacity === 0 && ch.recvCount > 0 && ch.queue.length === 0);
  const waitChannelOrCancel = (caller, ch) => new Promise((resolve) => {
    const cancelScopes = scopeAncestry(caller.scopeId); let done = false;
    const finish = () => { if (done) return; done = true; const pos = ch.waiters.indexOf(finish); if (pos >= 0) ch.waiters.splice(pos, 1); for (const sc of cancelScopes) sc.cancelWaiters.delete(finish); resolve(); };
    ch.waiters.push(finish); for (const sc of cancelScopes) sc.cancelWaiters.add(finish);
  });
  const env = {
    sched_init: () => {}, sched_shutdown: () => {},
    scope_enter: () => {
      const id = nextScope++, parentScopeId = currentFiber.scopeId, parent = parentScopeId !== 0n ? scopes.get(parentScopeId) : null;
      scopes.set(id, { id, parentScopeId, ownerFiberId: currentFiber.id, liveCount: 0, cancelled: parent ? parent.cancelled : false, firstError: null, drainWaiters: [], cancelWaiters: new Set(), children: new Set() });
      if (parent) parent.children.add(id);
      currentFiber.scopeId = id; return id;
    },
    scope_cancel: (id) => { cancelScopeTree(id); },
    scope_exit: wrapFiber(async (caller, id) => {
      const sc = scopes.get(id); if (!sc) return 0n;
      while (sc.liveCount > 0) await new Promise((r) => sc.drainWaiters.push(r));
      const firstError = sc.firstError, parentScopeId = sc.parentScopeId;
      cleanupScopeTree(id); caller.scopeId = parentScopeId;
      if (firstError !== null) throw firstError; return 0n;
    }, "scope_exit"),
    fiber_spawn: (scopeId, fiberId, envPointer) => {
      const sc = scopes.get(scopeId), taskId = nextFiber++, raw = getExports(); if (!sc) return 0n;
      const chain = scopeAncestry(scopeId); for (const anc of chain) anc.liveCount += 1;
      const childFiber = { id: taskId, scopeId };
      Promise.resolve().then(() => {
        const prev = currentFiber; currentFiber = childFiber; let runPromise;
        try { runPromise = Promise.resolve(wrapPromising(raw.sal_fiber_run)(fiberId, scopeId, envPointer)); } catch (e) { runPromise = Promise.reject(e); } finally { currentFiber = prev; }
        return runPromise.catch((e) => { if (sc.firstError === null) sc.firstError = e; cancelScopeTree(scopeId); }).finally(() => {
          for (const anc of chain) { anc.liveCount -= 1; if (anc.liveCount === 0) for (const wake of anc.drainWaiters.splice(0)) wake(); }
        });
      });
      return taskId;
    },
    fiber_yield: wrapFiber(async () => { await new Promise((r) => queueMicrotask(r)); }, "fiber_yield"),
    fiber_sleep_ms: wrapFiber(async (c, ms) => { await new Promise((r) => setTimeout(r, Math.max(0, Number(ms)))); return 0n; }, "fiber_sleep_ms"),
    fiber_is_cancelled: () => (isScopeCancelled(currentFiber.scopeId) ? 1n : 0n),
    fiber_current: () => currentFiber.id,
    fiber_park: wrapFiber(async (caller) => {
      if (preWoken.delete(caller.id) || isScopeCancelled(caller.scopeId)) return;
      await new Promise((resolve) => {
        const cancelScopes = scopeAncestry(caller.scopeId); let done = false;
        const finish = () => { if (done) return; done = true; if (parked.get(caller.id) === finish) parked.delete(caller.id); for (const sc of cancelScopes) sc.cancelWaiters.delete(finish); resolve(); };
        parked.set(caller.id, finish); for (const sc of cancelScopes) sc.cancelWaiters.add(finish);
      });
    }, "fiber_park"),
    fiber_wake: (id) => { const wake = parked.get(id); if (wake) { parked.delete(id); wake(); } else preWoken.add(id); },
    fiber_clock_us: () => BigInt(Math.round(performance.now() * 1000)),
    chan_new: (capacity) => makeChannel(capacity, true), chan_new_plain: (capacity) => makeChannel(capacity, false),
    chan_send: wrapFiber(async (caller, id, value) => {
      const ch = channels.get(id); if (!ch) return 0n;
      while (!canSendNow(ch) && !ch.closed && !isScopeCancelled(caller.scopeId)) await waitChannelOrCancel(caller, ch);
      if (ch.closed || isScopeCancelled(caller.scopeId)) return 0n;
      ch.queue.push(value); wakeChannel(ch); return 1n;
    }, "chan_send"),
    chan_recv: wrapFiber(async (caller, id) => {
      const ch = channels.get(id); if (!ch) return 0n;
      if (ch.queue.length === 0 && !ch.closed && !isScopeCancelled(caller.scopeId)) { ch.recvCount += 1; wakeChannel(ch); try { while (ch.queue.length === 0 && !ch.closed && !isScopeCancelled(caller.scopeId)) await waitChannelOrCancel(caller, ch); } finally { ch.recvCount -= 1; } }
      if (ch.queue.length === 0) return 0n;
      const token = nextReceiveToken++; receiveSlots.set(token, ch.queue.shift()); wakeChannel(ch); return token;
    }, "chan_recv"),
    chan_last_value: (token) => { const v = receiveSlots.get(token) ?? 0n; receiveSlots.delete(token); return v; },
    chan_close_sender: (id) => { const ch = channels.get(id); if (!ch) return; ch.senderCount -= 1; if (ch.senderCount <= 0) { ch.closed = true; wakeChannel(ch); } },
    chan_close_receiver: (id) => { const ch = channels.get(id); if (!ch) return; ch.closed = true; drainChannel(ch); wakeChannel(ch); },
    chan_clone_sender: (id) => { const ch = channels.get(id); if (ch) ch.senderCount += 1; return id; },
    chan_drop: (id) => { const ch = channels.get(id); if (ch) { ch.closed = true; drainChannel(ch); wakeChannel(ch); channels.delete(id); } },
    select_wait: wrapFiber(async (caller, armsPointer, count) => {
      const total = Number(count); if (total <= 0) return -1n;
      const startMs = Date.now();
      while (true) {
        const words = new BigInt64Array(getExports().memory.buffer, armsPointer, total * 8), nowMs = Date.now();
        let timed = -1, minDelay = Infinity, cancelledArm = -1; const watched = [], recvWatched = [];
        for (let i = 0; i < total; i++) {
          const base = i * 8, kind = Number(words[base]);
          if (kind === 3) { if (cancelledArm < 0) cancelledArm = i; continue; }
          if (kind === 2) { const rem = Math.max(0, startMs + Math.max(0, Number(words[base + 2])) - nowMs); if (rem < minDelay) { minDelay = rem; timed = i; } continue; }
          const ch = channels.get(words[base + 1]);
          if (kind === 0) { if (!ch) { words[base + 3] = 0n; return BigInt(i); } if (ch.queue.length > 0) { words[base + 2] = ch.queue.shift(); words[base + 3] = 1n; wakeChannel(ch); return BigInt(i); } if (ch.closed) { words[base + 3] = 0n; return BigInt(i); } watched.push(ch); recvWatched.push(ch); }
          else if (kind === 1) { if (!ch || ch.closed) { words[base + 3] = 0n; return BigInt(i); } if (canSendNow(ch)) { ch.queue.push(words[base + 2]); words[base + 3] = 1n; wakeChannel(ch); return BigInt(i); } watched.push(ch); }
        }
        if (isScopeCancelled(caller.scopeId)) return BigInt(cancelledArm);
        if (timed >= 0 && minDelay <= 0) return BigInt(timed);
        const cancelScopes = scopeAncestry(caller.scopeId);
        if (watched.length === 0 && timed < 0 && !(cancelledArm >= 0 && cancelScopes.length > 0)) return -1n;
        const hit = await new Promise((resolve) => {
          let done = false, timer = null; const onEvent = () => finish(-1);
          const finish = (res) => { if (done) return; done = true; if (timer !== null) clearTimeout(timer); for (const x of recvWatched) x.recvCount -= 1; for (const x of watched) { const p = x.waiters.indexOf(onEvent); if (p >= 0) x.waiters.splice(p, 1); } for (const sc of cancelScopes) sc.cancelWaiters.delete(onEvent); resolve(res); };
          for (const x of recvWatched) { x.recvCount += 1; wakeChannel(x); } for (const x of watched) x.waiters.push(onEvent); for (const sc of cancelScopes) sc.cancelWaiters.add(onEvent);
          if (timed >= 0) timer = setTimeout(() => finish(timed), minDelay);
        });
        if (hit >= 0) return BigInt(hit);
      }
    }, "select_wait"),
  };
  return { hasJspi: jspi, wrapSuspending, wrapPromising, env };
}
