// -*- mode: Bluespec; -*-
// `kernels/conc.sal` companion Quint `--mbt` driver. Imports every transition and invariant from
// the emitted `concModel` (`sal3 emit quint`, renamed by `tests/oracle/check_quint_kernel.sh`:
// namespace `kernels.conc` becomes `kernels__conc__*`), so nothing is duplicated. Enabling guards
// live here, while refused no-op steps are proved by Lean `ensures` and tested by `sal test`. Losing
// `select` claims stay enabled. Replay each trace with `sal3 test --replay <trace> kernels/conc.sal`
// (action names match the SAL transitions).
module conc_mbt {
  import concModel as M from "./conc_model"

  var scope: M::Kernels__conc__ScopeState
  var channel: M::Kernels__conc__ChannelState
  var selectWinner: int

  pure val ARMS = Set(0, 1, 2)

  val state: M::Kernels__conc__ConcState = { scope: scope, channel: channel, selectWinner: selectWinner }

  action applyState(nxt: M::Kernels__conc__ConcState): bool = all {
    scope' = nxt.scope, channel' = nxt.channel, selectWinner' = nxt.selectWinner,
  }

  action applySalR(res: M::SalR[M::Kernels__conc__ConcState]): bool = match res {
    | SalOk(nxt) => applyState(nxt)
    | SalFault(_) => all { false, applyState(M::kernels__conc__initialState) }
  }

  action initialState = applyState(M::kernels__conc__initialState)
  // `any` records `initialState` as state 0's `mbt::actionTaken`, the SAL fn replay calls.
  action init = any { initialState }

  action spawnChild = all { not(scope.scopeClosed), applySalR(M::kernels__conc__spawnChild(state)) }
  action cancelScope = all {
    not(scope.scopeClosed), not(scope.parentCancelled),
    applyState(M::kernels__conc__cancelScope(state)),
  }
  action finishChild = all { scope.activeChildren > 0, applySalR(M::kernels__conc__finishChild(state)) }
  action closeScope = all {
    M::kernels__conc__canCloseScope(scope.activeChildren), not(scope.scopeClosed),
    applyState(M::kernels__conc__closeScope(state)),
  }

  action channelSend = all {
    M::kernels__conc__canSendChannel(channel.chanLength, channel.chanCapacity, channel.chanClosed),
    applySalR(M::kernels__conc__channelSend(state)),
  }
  action channelRecv = all {
    M::kernels__conc__canRecvChannel(channel.chanLength),
    applySalR(M::kernels__conc__channelRecv(state)),
  }
  action channelClose = all { not(channel.chanClosed), applyState(M::kernels__conc__channelClose(state)) }

  action selectClaim(candidateArm: int): bool = applySalR(M::kernels__conc__selectClaim(state, candidateArm))

  action step = {
    nondet candidateArm = ARMS.oneOf()
    any {
      spawnChild, cancelScope, finishChild, closeScope,
      channelSend, channelRecv, channelClose, selectClaim(candidateArm),
    }
  }

  def valid(nxt: M::Kernels__conc__ConcState): bool = M::salHolds(M::kernels__conc__invariantAll(nxt))
  def withScope(nxt: M::Kernels__conc__ScopeState): M::Kernels__conc__ConcState = state.with("scope", nxt)
  def withChannel(nxt: M::Kernels__conc__ChannelState): M::Kernels__conc__ConcState = state.with("channel", nxt)

  val InvAll = M::salHolds(M::kernels__conc__invariantAll(state))

  // Exact non-vacuity witnesses (expected violations): a scope cancelled with children running
  // joins and closes; a channel fills to capacity, drains and closes; a `select` arm is claimed.
  val NotYetCancelled = not(scope.cancelledLive and scope.scopeClosed and scope.activeChildren == 0)
  val NotYetFullChannel = not(channel.wasFull and channel.chanLength == 0 and channel.chanClosed)
  val NotYetSelectClaimed = selectWinner < 0

  // Planted negative bugs (expected violations). Each one takes the step that a kernel without one
  // guard or one update would take from a reachable state, and the kernel's own predicate must
  // reject it. Where the bug does not apply, the step changes nothing.

  // The scope closes while a child is running, so the child outlives it.
  val NotYetOrphanedChildCaught = valid(withScope(scope.with("scopeClosed", true)))
  // A child spawned in a cancelled scope starts uncancelled.
  val NotYetUncancelledSpawnCaught = valid(if (scope.scopeClosed) state else
    withScope(scope.with("activeChildren", scope.activeChildren + 1).with("childCancelled", false)))

  pure def pushed(old: M::Kernels__conc__ChannelState): M::Kernels__conc__ChannelState =
    old.with("chanLength", old.chanLength + 1).with("sentTotal", old.sentTotal + 1)
      .with("sendCursor", (old.sendCursor + 1) % old.chanCapacity)

  // A send ignores capacity and overwrites the oldest unread slot.
  val NotYetOverfullSendCaught = valid(if (channel.chanClosed) state else withChannel(pushed(channel)))
  // A send ignores the close.
  val NotYetSendAfterCloseCaught =
    valid(if (channel.chanLength == channel.chanCapacity) state else withChannel(pushed(channel)))
  // A receive frees the slot but loses the message.
  val NotYetDroppedMessageCaught = valid(if (channel.chanLength == 0) state else
    withChannel(channel.with("chanLength", channel.chanLength - 1)
      .with("recvCursor", (channel.recvCursor + 1) % channel.chanCapacity)))
  // A receive hands out the message but leaves it queued, so it is delivered twice.
  val NotYetDoubleDeliveryCaught = valid(if (channel.chanLength == 0) state else
    withChannel(channel.with("recvTotal", channel.recvTotal + 1)))
  // A later claim overwrites the winner: the state looks valid, but the history check rejects it.
  val NotYetSecondWinnerCaught = ARMS.forall(arm =>
    M::kernels__conc__historyKept(state, state.with("selectWinner", arm)))
}
