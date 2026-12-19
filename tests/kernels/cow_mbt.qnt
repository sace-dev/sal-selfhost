// -*- mode: Bluespec; -*-
// Wave 1 flagship `kernels/cow.sal` companion Quint `--mbt` driver. Imports every transition and
// invariant from `sal emit quint --module cowModel` (namespace `kernels.cow` emits as
// `kernels__cow__*`), so nothing is duplicated; enabling guards live here, while disabled no-op
// paths are proved by Lean frame `ensures` and tested by `sal test`. Replay each trace with
// `sal test --replay <trace> kernels/cow.sal` (action names match the SAL transitions).
module cow_mbt {
  import cowModel as M from "./cow_model"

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

  val state: M::Kernels__cow__CowPool = {
    rc0: rc0, val0: val0, sec0: sec0, scrub0: scrub0,
    rc1: rc1, val1: val1, sec1: sec1, scrub1: scrub1,
    detached: detached,
  }

  action applyPool(nxt: M::Kernels__cow__CowPool): bool = all {
    rc0' = nxt.rc0, val0' = nxt.val0, sec0' = nxt.sec0, scrub0' = nxt.scrub0,
    rc1' = nxt.rc1, val1' = nxt.val1, sec1' = nxt.sec1, scrub1' = nxt.scrub1,
    detached' = nxt.detached,
  }

  action applySalR(res: M::SalR[M::Kernels__cow__CowPool]): bool = match res {
    | SalOk(nxt) => applyPool(nxt)
    | SalFault(_) => all { false, applyPool(M::kernels__cow__init) }
  }

  action init = applyPool(M::kernels__cow__init)

  action allocPlain(slot: int): bool = all {
    (if (slot == 0) rc0 == 0 else rc1 == 0),
    applySalR(M::kernels__cow__allocPlain(state, slot)),
  }

  action allocSecret(slot: int): bool = all {
    (if (slot == 0) rc0 == 0 else rc1 == 0),
    applySalR(M::kernels__cow__allocSecret(state, slot)),
  }

  action share(slot: int): bool = all {
    (if (slot == 0) (rc0 >= 1 and rc0 < 8) else (rc1 >= 1 and rc1 < 8)),
    applySalR(M::kernels__cow__share(state, slot)),
  }

  action writeSlot(req: { slot: int, nextVal: int }): bool = all {
    (if (req.slot == 0) (rc0 >= 1 and (rc0 == 1 or rc1 == 0)) else (rc1 >= 1 and (rc1 == 1 or rc0 == 0))),
    applySalR(M::kernels__cow__writeSlot(state, req)),
  }

  action dropSlot(slot: int): bool = all {
    (if (slot == 0) rc0 >= 1 else rc1 >= 1),
    applySalR(M::kernels__cow__dropSlot(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet nextVal = VALUES.oneOf()
    // `writeSlot` takes a `SlotWrite`; replay binds SAL parameters to picks by name (`req`).
    nondet req = Set({ slot: slot, nextVal: nextVal }).oneOf()
    any { allocPlain(slot), allocSecret(slot), share(slot), writeSlot(req), dropSlot(slot) }
  }

  val InvAll = M::kernels__cow__invAll(state)
  // Exact non-vacuity witnesses (expected violations proving rc >= 2 and a true detach are reachable):
  val NotYetShared = rc0 <= 1 and rc1 <= 1
  val NotYetDetached = not(detached)
}
