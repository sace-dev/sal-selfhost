// -*- mode: Bluespec; -*-
// Wave 1 `kernels/mvs.sal` companion Quint `--mbt` driver. Imports every transition, step
// decider and invariant from `sal emit quint --module mvsModel` (namespace `kernels.mvs` emits as
// `kernels__mvs__*`), so nothing is duplicated. Guards only drop SAL no-op steps (`StepSkip`):
// rejected aliasing / use-after-move steps stay enabled so `blocked` is reachable. Replay each
// trace with `sal test --replay <trace> kernels/mvs.sal` (action names match the SAL transitions).
module mvs_mbt {
  import mvsModel as M from "./mvs_model"

  // Stage 0 `sal test --replay` matches unqualified variant tags, but `sal emit quint` qualifies
  // namespaced variants, so the trace variables hold this unqualified mirror of `BindState`.
  type Bind = BindUninit | BindLive | BindEdit | BindMoved

  pure def toModel(b: Bind): M::Kernels__mvs__BindState = match b {
    | BindUninit => M::Kernels__mvs__BindUninit
    | BindLive => M::Kernels__mvs__BindLive
    | BindEdit => M::Kernels__mvs__BindEdit
    | BindMoved => M::Kernels__mvs__BindMoved
  }

  pure def fromModel(b: M::Kernels__mvs__BindState): Bind = match b {
    | Kernels__mvs__BindUninit => BindUninit
    | Kernels__mvs__BindLive => BindLive
    | Kernels__mvs__BindEdit => BindEdit
    | Kernels__mvs__BindMoved => BindMoved
  }

  var st0: Bind
  var must0: bool
  var rd0: int
  var st1: Bind
  var must1: bool
  var rd1: int
  var edited: bool
  var consumed: bool
  var blocked: bool

  pure val SLOTS = Set(0, 1)
  pure val MUSTS = Set(true, false)

  val state: M::Kernels__mvs__MvsState = {
    st0: toModel(st0), must0: must0, rd0: rd0,
    st1: toModel(st1), must1: must1, rd1: rd1,
    edited: edited, consumed: consumed, blocked: blocked,
  }

  def view(slot: int): M::Kernels__mvs__Slot = M::kernels__mvs__slotOf(state, slot)

  def accessEnabled(slot: int, mode: M::Kernels__mvs__AccessMode): bool =
    M::kernels__mvs__accessStep(view(slot).st, view(slot).rd, mode) != M::Kernels__mvs__StepSkip

  action applyState(nxt: M::Kernels__mvs__MvsState): bool = all {
    st0' = fromModel(nxt.st0), must0' = nxt.must0, rd0' = nxt.rd0,
    st1' = fromModel(nxt.st1), must1' = nxt.must1, rd1' = nxt.rd1,
    edited' = nxt.edited, consumed' = nxt.consumed, blocked' = nxt.blocked,
  }

  action applySalR(res: M::SalR[M::Kernels__mvs__MvsState]): bool = match res {
    | SalOk(nxt) => applyState(nxt)
    | SalFault(_) => all { false, applyState(M::kernels__mvs__init) }
  }

  action init = applyState(M::kernels__mvs__init)

  action bindVar(slot: int, isMust: bool): bool = all {
    M::kernels__mvs__bindStep(view(slot).st, view(slot).isMust) != M::Kernels__mvs__StepSkip,
    applyState(M::kernels__mvs__bindVar(state, slot, isMust)),
  }

  action beginRead(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeRead),
    applySalR(M::kernels__mvs__beginRead(state, slot)),
  }

  action endRead(slot: int): bool = all {
    view(slot).st == M::Kernels__mvs__BindLive and view(slot).rd > 0,
    applySalR(M::kernels__mvs__endRead(state, slot)),
  }

  action beginEdit(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeEdit),
    applyState(M::kernels__mvs__beginEdit(state, slot)),
  }

  action endEdit(slot: int): bool = all {
    view(slot).st == M::Kernels__mvs__BindEdit,
    applyState(M::kernels__mvs__endEdit(state, slot)),
  }

  action takeMove(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeTake),
    applyState(M::kernels__mvs__takeMove(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet isMust = MUSTS.oneOf()
    any { bindVar(slot, isMust), beginRead(slot), endRead(slot), beginEdit(slot), endEdit(slot), takeMove(slot) }
  }

  val InvAll = M::kernels__mvs__invAll(state)
  // Exact non-vacuity witnesses (expected violations): a granted `edit` borrow, a consumed
  // `must` binding, and a rejected aliasing / use-after-move access are all reachable.
  val NotYetEdited = not(edited)
  val NotYetConsumed = not(consumed)
  val NotYetBlocked = not(blocked)
}
