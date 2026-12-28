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

  var bindState0: Bind
  var isMust0: bool
  var readers0: int
  var bindState1: Bind
  var isMust1: bool
  var readers1: int
  var edited: bool
  var consumed: bool
  var blocked: bool

  pure val SLOTS = Set(0, 1)
  pure val MUSTS = Set(true, false)

  val state: M::Kernels__mvs__MvsState = {
    bindState0: toModel(bindState0), isMust0: isMust0, readers0: readers0,
    bindState1: toModel(bindState1), isMust1: isMust1, readers1: readers1,
    edited: edited, consumed: consumed, blocked: blocked,
  }

  def view(slot: int): M::Kernels__mvs__Slot = M::kernels__mvs__slotOf(state, slot)

  def accessEnabled(slot: int, mode: M::Kernels__mvs__AccessMode): bool =
    M::kernels__mvs__accessStep(view(slot).bindState, view(slot).readers, mode) != M::Kernels__mvs__StepSkip

  action applyState(nxt: M::Kernels__mvs__MvsState): bool = all {
    bindState0' = fromModel(nxt.bindState0), isMust0' = nxt.isMust0, readers0' = nxt.readers0,
    bindState1' = fromModel(nxt.bindState1), isMust1' = nxt.isMust1, readers1' = nxt.readers1,
    edited' = nxt.edited, consumed' = nxt.consumed, blocked' = nxt.blocked,
  }

  action applySalR(res: M::SalR[M::Kernels__mvs__MvsState]): bool = match res {
    | SalOk(nxt) => applyState(nxt)
    | SalFault(_) => all { false, applyState(M::kernels__mvs__initialState) }
  }

  action initialState = applyState(M::kernels__mvs__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action bindVariable(slot: int, isMust: bool): bool = all {
    M::kernels__mvs__bindStep(view(slot).bindState, view(slot).isMust) != M::Kernels__mvs__StepSkip,
    applyState(M::kernels__mvs__bindVariable(state, slot, isMust)),
  }

  action beginRead(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeRead),
    applySalR(M::kernels__mvs__beginRead(state, slot)),
  }

  action endRead(slot: int): bool = all {
    view(slot).bindState == M::Kernels__mvs__BindLive and view(slot).readers > 0,
    applySalR(M::kernels__mvs__endRead(state, slot)),
  }

  action beginEdit(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeEdit),
    applyState(M::kernels__mvs__beginEdit(state, slot)),
  }

  action endEdit(slot: int): bool = all {
    view(slot).bindState == M::Kernels__mvs__BindEdit,
    applyState(M::kernels__mvs__endEdit(state, slot)),
  }

  action takeMove(slot: int): bool = all {
    accessEnabled(slot, M::Kernels__mvs__ModeTake),
    applyState(M::kernels__mvs__takeMove(state, slot)),
  }

  action step = {
    nondet slot = SLOTS.oneOf()
    nondet isMust = MUSTS.oneOf()
    any {
      bindVariable(slot, isMust), beginRead(slot), endRead(slot),
      beginEdit(slot), endEdit(slot), takeMove(slot),
    }
  }

  val InvAll = M::kernels__mvs__invariantAll(state)
  // Exact non-vacuity witnesses (expected violations): a granted `edit` borrow, a consumed
  // `must` binding, and a rejected aliasing / use-after-move access are all reachable.
  val NotYetEdited = not(edited)
  val NotYetConsumed = not(consumed)
  val NotYetBlocked = not(blocked)
  // Planted negative bugs (expected violations): kernel invariant/guards must reject illegal transitions.
  val NotYetEditWhileReadCaught = M::kernels__mvs__invariantAll(if (readers0 > 0) state.with("bindState0", M::Kernels__mvs__BindEdit) else state)
  val NotYetUnconsumedMustExitCaught = not(isMust0 and bindState0 == BindLive and readers0 == 0 and readers1 == 0 and bindState1 != BindEdit and not(isMust1) and not(M::kernels__mvs__canScopeExit(state)))
  val NotYetUseAfterMoveCaught = not(bindState0 == BindMoved and M::kernels__mvs__accessStep(view(0).bindState, view(0).readers, M::Kernels__mvs__ModeEdit) == M::Kernels__mvs__StepBlock)
  val NotYetBorrowTransferCaught = not(bindState0 == BindEdit and M::kernels__mvs__accessStep(view(0).bindState, view(0).readers, M::Kernels__mvs__ModeTake) == M::Kernels__mvs__StepBlock)
}
