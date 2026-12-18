// -*- mode: Bluespec; -*-
// Gold Pattern 05 companion Quint `--mbt` driver for `05_quint_state_machine_and_replay.sal`.
// Imports transitions & invariants from `sal emit quint` (`CowPoolModel`), eliminating
// transition/invariant duplication; enabling guards live here while disabled no-op paths are
// proved by Lean frame `ensures` and tested by `sal test`.
module cow_slot_mbt {
  import CowPoolModel as M from "./cow_pool_model"

  var rc0: int
  var val0: int
  var sec0: bool
  var scrub0: bool
  var rc1: int
  var val1: int
  var sec1: bool
  var scrub1: bool
  var detached: bool

  pure val SLOTS = Set(0, 1)
  pure val VALUES = Set(7, 42, 99)

  val state: M::CowPool = {
    rc0: rc0, val0: val0, sec0: sec0, scrub0: scrub0,
    rc1: rc1, val1: val1, sec1: sec1, scrub1: scrub1,
    detached: detached,
  }

  action applyPool(nxt: M::CowPool): bool = all {
    rc0' = nxt.rc0, val0' = nxt.val0, sec0' = nxt.sec0, scrub0' = nxt.scrub0,
    rc1' = nxt.rc1, val1' = nxt.val1, sec1' = nxt.sec1, scrub1' = nxt.scrub1,
    detached' = nxt.detached,
  }

  action applySalR(res: M::SalR[M::CowPool]): bool = match res {
    | SalOk(nxt) => applyPool(nxt)
    | SalFault(_) => all { false, applyPool(M::init) }
  }

  action init = applyPool(M::init)

  action allocPlain(slot: int): bool = all {
    (if (slot == 0) rc0 == 0 else rc1 == 0),
    applyPool(M::allocPlain(state, slot)),
  }

  action allocSecret(slot: int): bool = all {
    (if (slot == 0) rc0 == 0 else rc1 == 0),
    applyPool(M::allocSecret(state, slot)),
  }

  action share(slot: int): bool = all {
    (if (slot == 0) (rc0 >= 1 and rc0 < 8) else (rc1 >= 1 and rc1 < 8)),
    applySalR(M::share(state, slot)),
  }

  action writeSlot(slot: int, nextVal: int): bool = all {
    (if (slot == 0) (rc0 >= 1 and (rc0 == 1 or rc1 == 0)) else (rc1 >= 1 and (rc1 == 1 or rc0 == 0))),
    applySalR(M::writeSlot(state, slot, nextVal)),
  }

  action dropSlot(slot: int): bool = all {
    (if (slot == 0) rc0 >= 1 else rc1 >= 1),
    applySalR(M::dropSlot(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet nextVal = VALUES.oneOf()
    any { allocPlain(slot), allocSecret(slot), share(slot), writeSlot(slot, nextVal), dropSlot(slot) }
  }

  val InvAll = M::invValidRc(state) and M::invScrubbedWhenFree(state)
  // Exact non-vacuity witnesses (expected violations proving rc >= 2 and a true detach are reachable):
  val NotYetShared = rc0 <= 1 and rc1 <= 1
  val NotYetDetached = not(detached)
}
