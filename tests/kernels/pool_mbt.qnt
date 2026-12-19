// -*- mode: Bluespec; -*-
// Wave 1 microkernel #13 `kernels/pool.sal` companion Quint `--mbt` driver. Imports every
// transition and invariant from `sal emit quint --module poolModel` (namespace `kernels.pool`
// emits as `kernels__pool__*`), so nothing is duplicated; enabling guards live here, while
// disabled no-op paths are proved by Lean frame `ensures` and tested by `sal test`. Replay each
// trace with `sal test --replay <trace> kernels/pool.sal` (action names match the SAL fns).
module pool_mbt {
  import poolModel as M from "./pool_model"

  // Unqualified tag mirror: `sal test --replay` matches ITF variant names exactly (`TagFree`),
  // while `sal emit quint` mangles namespaced variants (`Kernels__pool__TagFree`).
  type SlotTag = TagFree | TagLive | TagTombstone

  pure def toModel(tag: SlotTag): M::Kernels__pool__SlotTag = match tag {
    | TagFree => M::Kernels__pool__TagFree
    | TagLive => M::Kernels__pool__TagLive
    | TagTombstone => M::Kernels__pool__TagTombstone
  }

  pure def fromModel(tag: M::Kernels__pool__SlotTag): SlotTag =
    if (tag == M::Kernels__pool__TagFree) TagFree else if (tag == M::Kernels__pool__TagLive) TagLive else TagTombstone

  var tag0: SlotTag
  var generation0: int
  var value0: int
  var tag1: SlotTag
  var generation1: int
  var value1: int
  var reused: bool
  var tombstoned: bool
  var staleRejected: bool

  pure val SLOTS = Set(0, 1)
  pure val GENS = Set(1, 2, 3, 4)
  pure val VALUES = Set(7, 42, 99)

  val state: M::Kernels__pool__PoolState = {
    tag0: toModel(tag0), generation0: generation0, value0: value0,
    tag1: toModel(tag1), generation1: generation1, value1: value1,
    reused: reused, tombstoned: tombstoned, staleRejected: staleRejected,
  }

  action applyPool(nxt: M::Kernels__pool__PoolState): bool = all {
    tag0' = fromModel(nxt.tag0), generation0' = nxt.generation0, value0' = nxt.value0,
    tag1' = fromModel(nxt.tag1), generation1' = nxt.generation1, value1' = nxt.value1,
    reused' = nxt.reused, tombstoned' = nxt.tombstoned, staleRejected' = nxt.staleRejected,
  }

  action applySalR(res: M::SalR[M::Kernels__pool__PoolState]): bool = match res {
    | SalOk(nxt) => applyPool(nxt)
    | SalFault(_) => all { false, applyPool(M::kernels__pool__initialState) }
  }

  def tagOf(slot: int): SlotTag = if (slot == 0) tag0 else tag1

  action initialState = applyPool(M::kernels__pool__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action allocateSlot(request: { slot: int, initialValue: int }): bool = all {
    tagOf(request.slot) == TagFree,
    applyPool(M::kernels__pool__allocateSlot(state, request)),
  }

  action writeLive(handle: { slot: int, generation: int }, nextValue: int): bool = all {
    tagOf(handle.slot) == TagLive,
    applyPool(M::kernels__pool__writeLive(state, handle, nextValue)),
  }

  action freeSlot(handle: { slot: int, generation: int }): bool = all {
    tagOf(handle.slot) == TagLive,
    applySalR(M::kernels__pool__freeSlot(state, handle)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet requestedGeneration = GENS.oneOf()
    nondet initialValue = VALUES.oneOf()
    nondet nextValue = VALUES.oneOf()
    // `writeLive`/`freeSlot` take a `GenerationHandle`, `allocateSlot` an `AllocationRequest`;
    // replay binds SAL parameters to picks by name (`handle`, `request`).
    nondet handle = Set({ slot: slot, generation: requestedGeneration }).oneOf()
    nondet request = Set({ slot: slot, initialValue: initialValue }).oneOf()
    any { allocateSlot(request), writeLive(handle, nextValue), freeSlot(handle) }
  }

  val InvAll = M::kernels__pool__invariantAll(state)
  // Exact non-vacuity witnesses (expected violations: generation reuse, saturation, stale reject):
  val NotYetReused = not(reused)
  val NotYetTombstoned = not(tombstoned)
  val NotYetStaleRejected = not(staleRejected)
}
