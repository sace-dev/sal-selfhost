// -*- mode: Bluespec; -*-
// Gold Pattern 05 companion Quint `--mbt` driver for `05_quint_state_machine_and_replay.sal`.
// Imports transitions & invariants from `sal emit quint` (`CowPoolModel`), eliminating
// transition/invariant duplication; enabling guards live here while disabled no-op paths are
// proved by Lean frame `ensures` and tested by `sal test`.
module cow_slot_mbt {
  import CowPoolModel as M from "./cow_pool_model"

  var owners0: int
  var value0: int
  var secret0: bool
  var scrubbed0: bool
  var owners1: int
  var value1: int
  var secret1: bool
  var scrubbed1: bool
  var detached: bool

  pure val SLOTS = Set(0, 1)
  pure val VALUES = Set(7, 42, 99)

  val state: M::CowPool = {
    owners0: owners0, value0: value0, secret0: secret0, scrubbed0: scrubbed0,
    owners1: owners1, value1: value1, secret1: secret1, scrubbed1: scrubbed1,
    detached: detached,
  }

  action applyPool(updated: M::CowPool): bool = all {
    owners0' = updated.owners0, value0' = updated.value0, secret0' = updated.secret0, scrubbed0' = updated.scrubbed0,
    owners1' = updated.owners1, value1' = updated.value1, secret1' = updated.secret1, scrubbed1' = updated.scrubbed1,
    detached' = updated.detached,
  }

  action applySalR(outcome: M::SalR[M::CowPool]): bool = match outcome {
    | SalOk(updated) => applyPool(updated)
    | SalFault(_) => all { false, applyPool(M::initialState) }
  }

  action initialState = applyPool(M::initialState)
  // `any` records `initialState` as the action of state 0, which is the SAL function that replay calls.
  action init = any { initialState }

  action allocatePlain(slot: int): bool = all {
    (if (slot == 0) owners0 == 0 else owners1 == 0),
    applyPool(M::allocatePlain(state, slot)),
  }

  action allocateSecret(slot: int): bool = all {
    (if (slot == 0) owners0 == 0 else owners1 == 0),
    applyPool(M::allocateSecret(state, slot)),
  }

  action share(slot: int): bool = all {
    (if (slot == 0) (owners0 >= 1 and owners0 < 8) else (owners1 >= 1 and owners1 < 8)),
    applySalR(M::share(state, slot)),
  }

  action writeSlot(slot: int, nextValue: int): bool = all {
    (if (slot == 0) (owners0 >= 1 and (owners0 == 1 or owners1 == 0)) else (owners1 >= 1 and (owners1 == 1 or owners0 == 0))),
    applySalR(M::writeSlot(state, slot, nextValue)),
  }

  action dropSlot(slot: int): bool = all {
    (if (slot == 0) owners0 >= 1 else owners1 >= 1),
    applySalR(M::dropSlot(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet nextValue = VALUES.oneOf()
    any { allocatePlain(slot), allocateSecret(slot), share(slot), writeSlot(slot, nextValue), dropSlot(slot) }
  }

  val InvAll = M::ownerCountsAreValid(state) and M::freeSlotsAreScrubbed(state)
  // Exact non-vacuity witnesses (expected violations proving two owners and a true detach are reachable):
  val NotYetShared = owners0 <= 1 and owners1 <= 1
  val NotYetDetached = not(detached)
}
