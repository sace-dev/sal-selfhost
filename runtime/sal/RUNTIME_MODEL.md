# SAL Pure-SAL Runtime Model (`runtime/sal/`)

`runtime/sal/` is a **100% pure-SAL, zero-C runtime** compiled directly by `sal3` to LLVM IR and linked alongside user programs (`tests/bootstrap/sal1_main.c` is only a thin `main()` entrypoint stub).

```text
  User / Compiler LLVM IR
      │
      ├──► *_abi.sal             (zero-trap isolated-slice ABI seams: slab, containers, fiber, ...)
      ├──► rt_core_*.sal         (slab allocator, arenas, atomic refcounts, drop hooks, release)
      ├──► rt_collections_*.sal  (CoW List, Map, Set, Queue, Bytes, Pool, String) + rt_values_*.sal
      ├──► rt_os_*.sal + fiber*  (epoll / kqueue / IOCP reactor, select, channels, work-stealing fibers)
      └──► rt_host_*.sal         (compiler host bridges: batch check, parallel shard workers, cache)
```

---

## 1. Subsystem Layout

| Module Group | Files (`runtime/sal/`) | Responsibility |
| --- | --- | --- |
| **Core memory & lifecycle** | `rt_core_{slab,arena,counts,handles,own,release,reclaim,share,lifecycle,strings,storage,state,format,io,bridges}.sal` | Slab blocks, arenas, atomic refcounts, drop-hook dispatch, secret scrubbing (`atomicStore` + LLVM volatile `memset`), and handle release/reclaim. |
| **Collections & values** | `rt_collections_{list,list_slots,map,map_index,ordered,str,helpers}.sal`, `rt_values_{dec,queue}.sal` | O(1) CoW `List`, `Map`, `Set`, `Queue`, `Bytes`, `Pool`, `String`, and `Decimal128` runtime primitives. |
| **OS I/O & channels** | `rt_os_{poller_epoll,poller_kqueue,windows_iocp,reactor,select,chan,sockets,net*,process*,cli_fs,timer,blocking,sanitizer}.sal` | Platform pollers (Linux `epoll`, macOS `kqueue`, Windows `IOCP`), `select`, channels, sockets, processes, and timers. |
| **Work-stealing stackful fibers** | `rt_os_{sched,scope,stack,worker,start}.sal`, `fiber_ctx.sal`, `fiber_abi.sal`, `fiber_ctx_abi.sal`, `scope_abi.sal`, `channel_abi.sal` | Chase-Lev work-stealing scheduler, structured concurrency scopes, fiber stack/context switching, and channel wakeups. |
| **Compiler host bridges** | `rt_host_*.sal`, `rt_winhost*.sal` | Compiler-only host utilities for parallel checking, sharded LLVM emission workers, cache, commands, and filesystem/env queries. |
| **Zero-trap ABI seams** | `{slab,containers,fiber,fiber_ctx,channel,scope,reactor,glue,slots,values}_abi.sal` | Isolated-slice runtime ABI modules compiled with `--elide-proved` and zero arithmetic/trap runtime calls. |

- **Separate hosted Rust FFI:** Hosted stdlib FFI (TLS, crypto, durable FS) lives outside `runtime/sal/` in `runtime/stdlib_ffi/`, where **17 modules intentionally declare `#![forbid(unsafe_code)]`** and scrub via `zeroize`.

---

## 2. Zero-Overhead Non-Secret Fast Paths & Hybrid `Pool` CoW

- **Split secret vs. non-secret slot pops (`runtime/sal/rt_collections_list.sal`):**
  - `sal_rt_list_pop_slot` (`collectionsListPopSlot`) serves normal lists with zero scrubbing overhead.
  - `sal_rt_list_pop_slot_private` (`collectionsListPopSlotPrivate`) is emitted only for secret-bearing payloads so secret slots are zeroized on pop without penalizing non-secret hot loops.
- **Hybrid `Pool` CoW fast path (`runtime/sal/rt_collections_list_slots.sal::collectionsPoolCow` / `sal_rt_pool_cow`):**
  - Checks `atomicLoad<UInt8>(block + 46, Acquire) & 4 == 0` (the cross-thread shared flag bit) **and** local refcount `== 1` to mutate in place with zero allocation and zero atomic RMW on unshared pools.
  - When shared (`flags & 4 != 0` or `rc > 1`), allocates a fresh slab block, copies live slots, runs `retainHook` via `rt_core_visit_payload` for nested managed/secret payloads, and releases the old handle.

---

## 3. Strict ABI & Zero-Trap Invariants

- **Zero-trap ABI enforcement (`tests/bootstrap/bootstrap.sh`):**
  - Every pure-SAL ABI module (`slab_abi`, `containers_abi`, `fiber_abi`, `fiber_ctx_abi`, `channel_abi`, `scope_abi`, `reactor_abi`, `glue_abi`, `slots_abi`, `values_abi`) must emit **zero** `@sal_rt_has_arith_error` and **zero** `@sal_rt_set_trap` references in LLVM IR.
- **Pure-SAL CI ABI ratchets:**
  - `shell/native_ratchets_tests.sal` and `shell/native_ratchets_abi_tests.sal` pin the runtime ABI contract, symbol surface, and codegen invariants so accidental drift fails fast in CI without external C harnesses.
- **Freestanding `--no-runtime` boundary:**
  - Freestanding LLVM builds omit `runtime/sal/` entirely and lower traps directly to `@llvm.trap()` (`udf`/`ebreak`/`ud2`) with zero undefined `sal_rt_*` symbols.

---

## 4. Common Audit Traps

| Misconception | Ground Truth |
| --- | --- |
| "`tests/bootstrap/sal1_main.c` means there is still a C runtime." | `sal1_main.c` is only a thin `main()` entrypoint stub; all runtime logic lives in pure SAL under `runtime/sal/`. |
| "`sal_rt_list_pop_slot` forgot to scrub secrets." | Non-secret fast path by design; secret-bearing lists emit `sal_rt_list_pop_slot_private`. |
| "Replace `runtime/sal/` allocators/schedulers with `kernels/*.sal`." | Bounded `kernels/{pool,fiber_mem,sched}.sal` are finite-state Lean 4 / Quint proof models, not production slab/atomic runtimes. |
| "Use raw `ptr::write_volatile` inside `runtime/stdlib_ffi/`." | 17 modules in `runtime/stdlib_ffi/` intentionally declare `#![forbid(unsafe_code)]` and scrub via `zeroize`. |
