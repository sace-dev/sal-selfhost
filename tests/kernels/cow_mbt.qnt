// -*- mode: Bluespec; -*-
// Wave 1 flagship `kernels/cow.sal` companion Quint `--mbt` driver. Imports every transition and
// invariant from `sal emit quint --module cowModel` (namespace `kernels.cow` emits as
// `kernels__cow__*`), so nothing is duplicated; enabling guards live here, while disabled no-op
// paths are proved by Lean frame `ensures` and tested by `sal test`. Replay each trace with
// `sal test --replay <trace> kernels/cow.sal` (action names match the SAL transitions).
module cow_mbt {
  import cowModel as M from "./cow_model"

  var referenceCount0: int
  var value0: int
  var isSecret0: bool
  var scrub0: bool
  var referenceCount1: int
  var value1: int
  var isSecret1: bool
  var scrub1: bool
  var detached: bool

  pure val SLOTS = Set(0, 1)
  pure val VALUES = Set(7, 42, 99)

  val state: M::Kernels__cow__CowPool = {
    referenceCount0: referenceCount0, value0: value0, isSecret0: isSecret0, scrub0: scrub0,
    referenceCount1: referenceCount1, value1: value1, isSecret1: isSecret1, scrub1: scrub1,
    detached: detached,
  }

  action applyPool(nxt: M::Kernels__cow__CowPool): bool = all {
    referenceCount0' = nxt.referenceCount0, value0' = nxt.value0,
    isSecret0' = nxt.isSecret0, scrub0' = nxt.scrub0,
    referenceCount1' = nxt.referenceCount1, value1' = nxt.value1,
    isSecret1' = nxt.isSecret1, scrub1' = nxt.scrub1,
    detached' = nxt.detached,
  }

  action applySalR(res: M::SalR[M::Kernels__cow__CowPool]): bool = match res {
    | SalOk(nxt) => applyPool(nxt)
    | SalFault(_) => all { false, applyPool(M::kernels__cow__initialState) }
  }

  action initialState = applyPool(M::kernels__cow__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action allocatePlain(slot: int): bool = all {
    (if (slot == 0) referenceCount0 == 0 else referenceCount1 == 0),
    applySalR(M::kernels__cow__allocatePlain(state, slot)),
  }

  action allocateSecret(slot: int): bool = all {
    (if (slot == 0) referenceCount0 == 0 else referenceCount1 == 0),
    applySalR(M::kernels__cow__allocateSecret(state, slot)),
  }

  action share(slot: int): bool = all {
    (if (slot == 0) (referenceCount0 >= 1 and referenceCount0 < 8)
     else (referenceCount1 >= 1 and referenceCount1 < 8)),
    applySalR(M::kernels__cow__share(state, slot)),
  }

  action writeSlot(request: { slot: int, nextValue: int }): bool = all {
    (if (request.slot == 0) (referenceCount0 >= 1 and (referenceCount0 == 1 or referenceCount1 == 0))
     else (referenceCount1 >= 1 and (referenceCount1 == 1 or referenceCount0 == 0))),
    applySalR(M::kernels__cow__writeSlot(state, request)),
  }

  action dropSlot(slot: int): bool = all {
    (if (slot == 0) referenceCount0 >= 1 else referenceCount1 >= 1),
    applySalR(M::kernels__cow__dropSlot(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet nextValue = VALUES.oneOf()
    // `writeSlot` takes a `SlotWrite`; replay binds SAL parameters to picks by name (`request`).
    nondet request = Set({ slot: slot, nextValue: nextValue }).oneOf()
    any { allocatePlain(slot), allocateSecret(slot), share(slot), writeSlot(request), dropSlot(slot) }
  }

  val InvAll = M::kernels__cow__invariantAll(state)
  // Exact non-vacuity witnesses (expected violations proving referenceCount >= 2 and a true detach are reachable):
  val NotYetShared = referenceCount0 <= 1 and referenceCount1 <= 1
  val NotYetDetached = not(detached)
}
