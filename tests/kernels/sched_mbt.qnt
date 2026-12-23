// -*- mode: Bluespec; -*-
// `kernels/sched.sal` companion Quint `--mbt` driver. Imports every transition and invariant from the
// emitted `schedModel`, so nothing is duplicated; enabling guards live here, while disabled no-op paths
// are proved by Lean frame `ensures` and tested by `sal test`. Replay each trace with
// `sal test --replay <trace> kernels/sched.sal` (action names match the SAL transitions).
module sched_mbt {
  import schedModel as M from "./sched_model"

  // Unqualified mirror of `WorkerMode`: replay matches ITF variant names exactly (`WorkerAwake`), while
  // `sal emit quint` qualifies namespaced variants (`Kernels__sched__WorkerAwake`).
  type Mode = WorkerAwake | WorkerRunning | WorkerParking | WorkerParked

  pure def toModel(mode: Mode): M::Kernels__sched__WorkerMode = match mode {
    | WorkerAwake => M::Kernels__sched__WorkerAwake
    | WorkerRunning => M::Kernels__sched__WorkerRunning
    | WorkerParking => M::Kernels__sched__WorkerParking
    | WorkerParked => M::Kernels__sched__WorkerParked
  }

  pure def fromModel(mode: M::Kernels__sched__WorkerMode): Mode =
    if (mode == M::Kernels__sched__WorkerAwake) WorkerAwake else if (mode == M::Kernels__sched__WorkerRunning) WorkerRunning
    else if (mode == M::Kernels__sched__WorkerParking) WorkerParking else WorkerParked

  var top: int
  var bottom: int
  var stealTicket: int
  var globalCount: int
  var spawnedCount: int
  var claimedCount: int
  var doneCount: int
  var ownerMode: Mode
  var thiefMode: Mode
  var pendingWake: bool
  var stolen: bool
  var woken: bool

  val state: M::Kernels__sched__SchedState = {
    top: top, bottom: bottom, stealTicket: stealTicket, globalCount: globalCount,
    spawnedCount: spawnedCount, claimedCount: claimedCount, doneCount: doneCount,
    ownerMode: toModel(ownerMode), thiefMode: toModel(thiefMode),
    pendingWake: pendingWake, stolen: stolen, woken: woken,
  }

  action applyState(nxt: M::Kernels__sched__SchedState): bool = all {
    top' = nxt.top, bottom' = nxt.bottom, stealTicket' = nxt.stealTicket, globalCount' = nxt.globalCount,
    spawnedCount' = nxt.spawnedCount, claimedCount' = nxt.claimedCount, doneCount' = nxt.doneCount,
    ownerMode' = fromModel(nxt.ownerMode), thiefMode' = fromModel(nxt.thiefMode),
    pendingWake' = nxt.pendingWake, stolen' = nxt.stolen, woken' = nxt.woken,
  }

  action applySalR(res: M::SalR[M::Kernels__sched__SchedState]): bool = match res {
    | SalOk(nxt) => applyState(nxt)
    | SalFault(_) => all { false, applyState(M::kernels__sched__initialState) }
  }

  def modeOf(worker: int): Mode = if (worker == 0) ownerMode else thiefMode
  pure def isUp(mode: Mode): bool = mode == WorkerAwake or mode == WorkerRunning

  action initialState = applyState(M::kernels__sched__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action ownerPush = all {
    isUp(ownerMode) and bottom - top < M::kernels__sched__dequeCapacity, applySalR(M::kernels__sched__ownerPush(state)),
  }
  action injectTask = applySalR(M::kernels__sched__injectTask(state))
  action ownerPop = all { ownerMode == WorkerAwake and bottom > top, applySalR(M::kernels__sched__ownerPop(state)) }
  action thiefSteal = all {
    thiefMode == WorkerAwake and (stealTicket >= 0 or bottom > top), applySalR(M::kernels__sched__thiefSteal(state)),
  }

  action takeGlobal(worker: int): bool = all {
    modeOf(worker) == WorkerAwake and globalCount > 0, applySalR(M::kernels__sched__takeGlobal(state, worker)),
  }

  action workerPark(worker: int): bool = all {
    modeOf(worker) == WorkerParking
      or (modeOf(worker) == WorkerAwake and bottom == top and globalCount == 0 and not(pendingWake)),
    applySalR(M::kernels__sched__workerPark(state, worker)),
  }

  action workerWake(worker: int): bool = all {
    modeOf(worker) == WorkerParked and pendingWake, applyState(M::kernels__sched__workerWake(state, worker)),
  }

  action completeTask(worker: int): bool = all {
    modeOf(worker) == WorkerRunning, applySalR(M::kernels__sched__completeTask(state, worker)),
  }

  action step = {
    nondet worker = Set(0, 1).oneOf() // the owner of the deque and the thief
    any { ownerPush, injectTask, ownerPop, thiefSteal, takeGlobal(worker),
      workerPark(worker), workerWake(worker), completeTask(worker) }
  }

  def holds(nxt: M::Kernels__sched__SchedState): bool = M::salHolds(M::kernels__sched__invariantAll(nxt))

  val InvAll = holds(state)
  // Exact non-vacuity witnesses (expected violations): a task stolen across workers, a parked worker woken
  // for new work, and a task taken through its whole life are all reachable.
  val NotYetStolen = not(stolen)
  val NotYetParkedAndWoken = not(woken)
  val NotYetCompleted = doneCount == 0

  // Planted negative bugs (expected violations): each takes one wrong step from a reachable state, and
  // `invariantAll` has to reject where it lands. Never "fix" them.
  // The owner takes the last item without winning it at `top`, so a thief's ticket still matches.
  val NotYetRacyPopCaught = (ownerMode == WorkerAwake and bottom == top + 1 and stealTicket == top) implies
    holds({ ...state, bottom: bottom - 1, claimedCount: claimedCount + 1, ownerMode: M::Kernels__sched__WorkerRunning })
  // The thief runs the item of a stale ticket: the owner claimed it first, so it runs twice.
  val NotYetDoubleRunCaught = (thiefMode == WorkerAwake and stealTicket >= 0 and stealTicket < top) implies
    holds({ ...state, stealTicket: -1, claimedCount: claimedCount + 1, thiefMode: M::Kernels__sched__WorkerRunning })
  // A task arrives while no worker is up, and nobody is called.
  val NotYetSilentInjectCaught = (not(isUp(ownerMode)) and not(isUp(thiefMode)) and not(pendingWake)) implies
    holds({ ...state, globalCount: globalCount + 1, spawnedCount: spawnedCount + 1 })
  // A parking worker uses up the wakeup and sleeps without looking again.
  val NotYetBlindParkCaught = (thiefMode == WorkerParking and pendingWake) implies
    holds({ ...state, thiefMode: M::Kernels__sched__WorkerParked, pendingWake: false })
}
