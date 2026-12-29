// -*- mode: Bluespec; -*-
// `kernels/fiber_mem.sal` companion Quint `--mbt` driver (imports emitted `fiber_memModel`).
module fiber_mem_mbt {
  import fiber_memModel as M from "./fiber_mem_model"
  var slab0: M::Kernels__fiber_mem__FiberSlab
  var slab1: M::Kernels__fiber_mem__FiberSlab
  var detached: bool
  var drained: bool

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
    nondet request = Set({ slot: slot, worker: worker, nextValue: nextValue }).oneOf()
    any {
      allocateLocal(worker, isSecret), promoteShared(slot), retainShared(slot),
      writeShared(request), dropOnWorker(slot, worker), drainRemote(worker),
    }
  }

  // Planted bugs, never part of `step`. Each is the identity where the bug does not apply.
  def unscrubbedFree: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1 and slab0.isSecret)
      { ...state, slab0: { ...slab0, referenceCount: 0, localFree: 1, isShared: false } }
    else state

  def misroutedFree: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1)
      { ...state,
        slab0: { ...slab0, referenceCount: 0, value: 0, isShared: false, scrubbed: true },
        slab1: { ...slab1, localFree: slab1.localFree + 1 } }
    else state

  def unflaggedRetain: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.referenceCount == 1 and not(slab0.isShared))
      { ...state, slab0: { ...slab0, referenceCount: 2 } }
    else state

  // Buggy 2-state signed RC write: mutates a shared (`-rc <= -2`) block in place without detaching.
  def sharedWriteInPlaceBug: M::Kernels__fiber_mem__FiberMemState =
    if (slab0.isShared and slab0.referenceCount >= 2)
      { ...state, slab0: { ...slab0, value: slab0.value + 1 } }
    else state

  action stepUnscrubbedFree = any { step, applyState(unscrubbedFree) }
  action stepMisroutedFree = any { step, applyState(misroutedFree) }
  action stepUnflaggedRetain = any { step, applyState(unflaggedRetain) }
  action stepSharedWriteInPlaceBug = any { step, applyState(sharedWriteInPlaceBug) }

  val signedStateOk =
    slab0.referenceCount == 0 or
    (match M::kernels__fiber_mem__signedCountEncode(slab0.referenceCount, slab0.isShared) {
      | SalOk(sc) =>
        M::kernels__fiber_mem__signedCountMarkShared(sc) == M::kernels__fiber_mem__signedCountEncode(slab0.referenceCount, true) and
        (not(slab0.isShared) or sc != 1)
      | SalFault(_) => false
    })
  val InvAll = M::kernels__fiber_mem__invariantAll(state) and signedStateOk
  // Exact non-vacuity witnesses:
  val NotYetShared = not(slab0.isShared and slab0.referenceCount >= 2) and not(slab1.isShared and slab1.referenceCount >= 2)
  val NotYetRemoteFreed = not(drained)
  val NotYetDetached = not(detached)
  // Planted-bug witnesses (expected violations: `InvAll` / `stepValid` rejects each bug from a reachable state):
  val NotYetUnscrubbedFreeCaught = M::kernels__fiber_mem__invariantAll(unscrubbedFree)
  val NotYetMisroutedFreeCaught = M::kernels__fiber_mem__invariantAll(misroutedFree)
  val NotYetUnflaggedRetainCaught = M::kernels__fiber_mem__invariantAll(unflaggedRetain)
  val NotYetSharedWriteInPlaceBugCaught = M::kernels__fiber_mem__stepValid(state, sharedWriteInPlaceBug)
}
