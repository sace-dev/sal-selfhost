// JSPI (`WebAssembly.Suspending` / `WebAssembly.promising`) + cooperative fiber scheduler host imports.
export function hasWebAssemblyJspi() {
  return (
    typeof WebAssembly !== "undefined" &&
    typeof WebAssembly.Suspending === "function" &&
    typeof WebAssembly.promising === "function"
  );
}

export function createSalFiberEnv(getExports) {
  const jspi = hasWebAssemblyJspi();
  const wrapSuspending = (target) => (jspi ? new WebAssembly.Suspending(target) : target);
  const wrapPromising = (target) =>
    jspi ? WebAssembly.promising(target) : (...argumentsList) => Promise.resolve(target(...argumentsList));
  let nextScope = 1n, nextFiber = 1n, nextChannel = 1n, lastChannelValue = 0n;
  const scopes = new Map(), channels = new Map(), parked = new Map(), cancelledScopes = new Set();

  const closeChannel = (id) => {
    const channel = channels.get(id);
    if (!channel) return;
    channel.closed = true;
    while (channel.waiters.length) channel.waiters.shift()();
  };

  return {
    hasJspi: jspi,
    wrapSuspending,
    wrapPromising,
    env: {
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
        const taskId = nextFiber++;
        const raw = getExports();
        const tasks = scopes.get(scopeId);
        const promise = Promise.resolve().then(() => wrapPromising(raw.sal_fiber_run)(fiberId, scopeId, envPointer));
        if (tasks) tasks.push(promise);
        return taskId;
      },
      fiber_yield: wrapSuspending(() => new Promise((resolve) => queueMicrotask(resolve))),
      fiber_sleep_ms: wrapSuspending((millis) => new Promise((resolve) => setTimeout(() => resolve(0n), Math.max(0, Number(millis))))),
      fiber_is_cancelled: () => (cancelledScopes.size > 0 ? 1n : 0n),
      fiber_current: () => 0n,
      fiber_park: wrapSuspending(() => new Promise((resolve) => parked.set(0n, resolve))),
      fiber_wake: (id) => { const wake = parked.get(id); if (wake) { parked.delete(id); wake(); } },
      fiber_clock_us: () => BigInt(Math.round(performance.now() * 1000)),
      chan_new: (capacity) => { const id = nextChannel++; channels.set(id, { capacity: Math.max(1, Number(capacity)), queue: [], waiters: [], closed: false }); return id; },
      chan_new_plain: (capacity) => { const id = nextChannel++; channels.set(id, { capacity: Math.max(1, Number(capacity)), queue: [], waiters: [], closed: false }); return id; },
      chan_send: wrapSuspending(async (id, value) => {
        const channel = channels.get(id);
        if (!channel || channel.closed) return 0n;
        channel.queue.push(value);
        const waiter = channel.waiters.shift();
        if (waiter) waiter();
        return 1n;
      }),
      chan_recv: wrapSuspending(async (id) => {
        const channel = channels.get(id);
        if (!channel) return 0n;
        while (channel.queue.length === 0 && !channel.closed) {
          await new Promise((resolve) => channel.waiters.push(resolve));
        }
        if (channel.queue.length === 0) return 0n;
        lastChannelValue = channel.queue.shift();
        return 1n;
      }),
      chan_last_value: () => lastChannelValue,
      chan_close_sender: closeChannel,
      chan_close_receiver: closeChannel,
      chan_clone_sender: (id) => id,
      chan_drop: (id) => { channels.delete(id); },
      select_wait: wrapSuspending(async (armsPointer, count) => {
        const memory = getExports()?.memory;
        const total = Number(count);
        const words = new BigInt64Array(memory.buffer, armsPointer, total * 8);
        for (let index = 0; index < total; index++) {
          const kind = Number(words[index * 8]);
          if (kind === 3 && cancelledScopes.size > 0) return BigInt(index);
          if (kind === 2) {
            await new Promise((resolve) => setTimeout(resolve, Math.max(0, Number(words[index * 8 + 2]))));
            return BigInt(index);
          }
        }
        return 0n;
      }),
    },
  };
}
