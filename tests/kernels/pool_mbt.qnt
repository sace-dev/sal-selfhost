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

  pure def toM(t: SlotTag): M::Kernels__pool__SlotTag = match t {
    | TagFree => M::Kernels__pool__TagFree
    | TagLive => M::Kernels__pool__TagLive
    | TagTombstone => M::Kernels__pool__TagTombstone
  }

  pure def ofM(t: M::Kernels__pool__SlotTag): SlotTag =
    if (t == M::Kernels__pool__TagFree) TagFree else if (t == M::Kernels__pool__TagLive) TagLive else TagTombstone

  var tag0: SlotTag
  var gen0: int
  var val0: int
  var tag1: SlotTag
  var gen1: int
  var val1: int
  var reused: bool
  var tombstoned: bool
  var staleRejected: bool

  pure val SLOTS = Set(0, 1)
  pure val GENS = Set(1, 2, 3, 4)
  pure val VALUES = Set(7, 42, 99)

  val state: M::Kernels__pool__PoolState = {
    tag0: toM(tag0), gen0: gen0, val0: val0,
    tag1: toM(tag1), gen1: gen1, val1: val1,
    reused: reused, tombstoned: tombstoned, staleRejected: staleRejected,
  }

  action applyPool(nxt: M::Kernels__pool__PoolState): bool = all {
    tag0' = ofM(nxt.tag0), gen0' = nxt.gen0, val0' = nxt.val0,
    tag1' = ofM(nxt.tag1), gen1' = nxt.gen1, val1' = nxt.val1,
    reused' = nxt.reused, tombstoned' = nxt.tombstoned, staleRejected' = nxt.staleRejected,
  }

  action applySalR(res: M::SalR[M::Kernels__pool__PoolState]): bool = match res {
    | SalOk(nxt) => applyPool(nxt)
    | SalFault(_) => all { false, applyPool(M::kernels__pool__init) }
  }

  def tagOf(slot: int): SlotTag = if (slot == 0) tag0 else tag1

  action init = applyPool(M::kernels__pool__init)

  action allocSlot(req: { slot: int, initVal: int }): bool = all {
    tagOf(req.slot) == TagFree,
    applyPool(M::kernels__pool__allocSlot(state, req)),
  }

  action writeLive(h: { slot: int, gen: int }, nextVal: int): bool = all {
    tagOf(h.slot) == TagLive,
    applyPool(M::kernels__pool__writeLive(state, h, nextVal)),
  }

  action freeSlot(h: { slot: int, gen: int }): bool = all {
    tagOf(h.slot) == TagLive,
    applySalR(M::kernels__pool__freeSlot(state, h)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet reqGen = GENS.oneOf()
    nondet initVal = VALUES.oneOf()
    nondet nextVal = VALUES.oneOf()
    // `writeLive`/`freeSlot` take a `GenHandle`, `allocSlot` a `SlotInit`; replay binds SAL
    // parameters to picks by name (`h`, `req`).
    nondet h = Set({ slot: slot, gen: reqGen }).oneOf()
    nondet req = Set({ slot: slot, initVal: initVal }).oneOf()
    any { allocSlot(req), writeLive(h, nextVal), freeSlot(h) }
  }

  val InvAll = M::kernels__pool__invAll(state)
  // Exact non-vacuity witnesses (expected violations: generation reuse, saturation, stale reject):
  val NotYetReused = not(reused)
  val NotYetTombstoned = not(tombstoned)
  val NotYetStaleRejected = not(staleRejected)
}
