// -*- mode: Bluespec; -*-
// `kernels/fiber_mem.sal` companion Quint `--mbt` driver. Imports every transition and invariant
// from `sal3 emit quint`, which `tests/oracle/check_quint_kernel.sh` writes as module
// `fiber_memModel`, so nothing is duplicated; enabling guards live here, while disabled no-op paths
// are proved by Lean frame `ensures` and tested by `sal3 test`. Replay each trace with
// `sal3 test --replay <trace> kernels/fiber_mem.sal` (action names match the SAL transitions).
module fiber_mem_mbt {
  import fiber_memModel as M from "./fiber_mem_model"

  var slab0: M::Kernels__fiber_mem__FiberSlab
  var slab1: M::Kernels__fiber_mem__FiberSlab
  var detached: bool
  var drained: bool

  // Slot 0 is the slab of worker 0 and slot 1 that of worker 1.
  pure val SLOTS = Set(0, 1)
  pure val WORKERS = Set(0, 1)
  pure val VALUES = Set(7, 42, 99)

  val state: M::Kernels__fiber_mem__FiberMemState =
    { slab0: slab0, slab1: slab1, detached: detached, drained: drained }

  action applyState(nxt: M::Kernels__fiber_mem__FiberMemState): bool = all {
    slab0' = nxt.slab0, slab1' = nxt.slab1, detached' = nxt.detached, drained' = nxt.drained,
  }

  action applySalR(res: M::SalR[M::Kernels__fiber_mem__FiberMemState]): bool = match res {
    | SalOk(nxt) => applyState(nxt)
    | SalFault(_) => all { false, applyState(state) }
  }

  def slabOf(slot: int): M::Kernels__fiber_mem__FiberSlab = if (slot == 0) slab0 else slab1

  action initialState = applyState(M::kernels__fiber_mem__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action allocateLocal(worker: int, isSecret: bool): bool = all {
    slabOf(worker).localFree == 1,
    applySalR(M::kernels__fiber_mem__allocateLocal(state, worker, isSecret)),
  }

  action promoteShared(slot: int): bool = all {
    slabOf(slot).referenceCount >= 1 and not(slabOf(slot).isShared),
    applySalR(M::kernels__fiber_mem__promoteShared(state, slot)),
  }

  action retainShared(slot: int): bool = all {
    slabOf(slot).isShared and slabOf(slot).referenceCount < 8,
    applySalR(M::kernels__fiber_mem__retainShared(state, slot)),
  }

  action writeShared(request: { slot: int, worker: int, nextValue: int }): bool = all {
    slabOf(request.slot).referenceCount == 1 or
      (slabOf(request.slot).referenceCount > 1 and slabOf(request.worker).localFree == 1),
    applySalR(M::kernels__fiber_mem__writeShared(state, request)),
  }

  action dropOnWorker(slot: int, worker: int): bool = all {
    slabOf(slot).referenceCount >= 1,
    applySalR(M::kernels__fiber_mem__dropOnWorker(state, slot, worker)),
  }

  action drainRemote(worker: int): bool = all {
    slabOf(worker).remotePending == 1,
    applySalR(M::kernels__fiber_mem__drainRemote(state, worker)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet worker = WORKERS.oneOf()
    nondet isSecret = Set(false, true).oneOf()
    nondet nextValue = VALUES.oneOf()
    // `writeShared` takes a `SharedWrite`; replay binds SAL parameters to picks by name (`request`).
    nondet request = Set({ slot: slot, worker: worker, nextValue: nextValue }).oneOf()
    any {
      allocateLocal(worker, isSecret), promoteShared(slot), retainShared(slot),
      writeShared(request), dropOnWorker(slot, worker), drainRemote(worker),
    }
  }

  // Planted bugs, never part of `step`. Each is the identity where the bug does not apply.
  // The last drop of a secret frees the block and leaves the payload in it.
  def unscrubbedFree: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1 and slab0.isSecret)
      { ...state, slab0: { ...slab0, referenceCount: 0, localFree: 1, isShared: false } }
    else state

  // Worker 1 drops the last reference to a block of worker 0 and keeps it in its own pool.
  def misroutedFree: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1)
      { ...state,
        slab0: { ...slab0, referenceCount: 0, value: 0, isShared: false, scrubbed: true },
        slab1: { ...slab1, localFree: slab1.localFree + 1 } }
    else state

  // A second reference is handed out before the block is flagged.
  def unflaggedRetain: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1 and not(slab0.isShared))
      { ...state, slab0: { ...slab0, referenceCount: 2 } }
    else state

  // `quint run --step=<one of these> --invariant=InvAll` must report a violation.
  action stepUnscrubbedFree = any { step, applyState(unscrubbedFree) }
  action stepMisroutedFree = any { step, applyState(misroutedFree) }
  action stepUnflaggedRetain = any { step, applyState(unflaggedRetain) }

  val InvAll = M::kernels__fiber_mem__invariantAll(state)
  // Exact non-vacuity witnesses (expected violations: a flagged block with several references, a
  // remote free that its owner has drained, and a detach are reachable):
  val NotYetShared = not(slab0.isShared and slab0.referenceCount >= 2) and not(slab1.isShared and slab1.referenceCount >= 2)
  val NotYetRemoteFreed = not(drained)
  val NotYetDetached = not(detached)
  // Planted-bug witnesses (expected violations: `InvAll` rejects each bug from a reachable state):
  val NotYetUnscrubbedFreeCaught = M::kernels__fiber_mem__invariantAll(unscrubbedFree)
  val NotYetMisroutedFreeCaught = M::kernels__fiber_mem__invariantAll(misroutedFree)
  val NotYetUnflaggedRetainCaught = M::kernels__fiber_mem__invariantAll(unflaggedRetain)
}
