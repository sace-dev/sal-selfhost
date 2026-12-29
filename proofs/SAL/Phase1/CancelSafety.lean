import SAL.Phase1.ClosuresCancel

/-!
# Cancellation is an atomic ownership transition

After `Cancel`, no `must` obligation still names a cancelled task, closure, or transfer
endpoint: each was delivered, returned, or reclaimed in the same step. Consumption is
permanently terminal across arbitrary multi-step traces, so a resource can never be
consumed twice.
-/

namespace SAL.Phase1

/-- Whether a holder still points at a cancelled task, closure, or transfer endpoint. -/
def Cancel.orphans (k : Cancel) : Holder → Bool
  | .task t => k.doomed t
  | .closure c => k.doomedClosure c
  | .transit s d => k.doomed s || k.doomed d
  | .consumed => false
  | .finalized => false

/-- An in-flight transfer touching the cancelled subtree is delivered to the receiver,
    returned to the sender, or reclaimed by the heir: atomically, never lost. -/
theorem cancel_transit_outcome (k : Cancel) {s d : Nat} (touch : (k.doomed s || k.doomed d) = true) :
    k.retarget (.transit s d) = .task d ∨ k.retarget (.transit s d) = .task s ∨
      k.retarget (.transit s d) = k.heir := by
  simp only [Cancel.retarget, touch, ite_true]
  split
  · exact .inl rfl
  · split
    · exact .inr (.inl rfl)
    · exact .inr (.inr rfl)

theorem cancel_retarget_resolved (k : Cancel) (heirOk : k.orphans k.heir = false) (o : Holder) :
    k.orphans (k.retarget o) = false := by
  cases o with
  | task t => simp only [Cancel.retarget]; split <;> simp_all [Cancel.orphans]
  | closure c => simp only [Cancel.retarget]; split <;> simp_all [Cancel.orphans]
  | transit s d =>
    simp only [Cancel.retarget]
    split
    · split
      · simp_all [Cancel.orphans]
      · split <;> simp_all [Cancel.orphans]
    · simp_all [Cancel.orphans]
  | consumed => rfl
  | finalized => rfl

/-- After cancelling a subtree (with a surviving heir), no obligation is orphaned. -/
theorem cancel_leaves_no_orphan {s s' : MustState} {k : Cancel} (heirOk : k.orphans k.heir = false)
    (step : mustStep s (.cancel k) = some s') : ∀ e ∈ s'.ledger, k.orphans e.2 = false := by
  simp only [mustStep, Option.some.injEq] at step; subst step; intro e he
  obtain ⟨x, _, rfl⟩ := List.mem_map.mp he
  exact cancel_retarget_resolved k heirOk x.2

/-- Execute a finite sequence of `must` transitions from left to right. -/
def mustSteps : MustState → List MustAction → Option MustState
  | s, [] => some s
  | s, a :: rest => (mustStep s a).bind fun s' => mustSteps s' rest

private theorem withLedger_move_consumed {s s' : MustState} {r r' : Nat} {old new : Holder}
    (hne : old ≠ .consumed) (hc : (r, Holder.consumed) ∈ s.ledger)
    (h : s.withLedger (moveEntry s.ledger r' old new) = some s') :
    (r, Holder.consumed) ∈ s'.ledger := by
  cases hm : moveEntry s.ledger r' old new with
  | none => simp [hm, MustState.withLedger] at h
  | some l' =>
    simp [hm, MustState.withLedger] at h; subst h
    unfold moveEntry at hm; split at hm
    · cases hm; exact List.mem_map.mpr ⟨(r, .consumed), hc, by simp [Ne.symm hne]⟩
    · cases hm

/-- A single `mustStep` never un-consumes an already-consumed linear resource. -/
theorem consumed_preserved_step {s s' : MustState} {r : Nat} {a : MustAction}
    (hc : (r, Holder.consumed) ∈ s.ledger) (step : mustStep s a = some s') :
    (r, Holder.consumed) ∈ s'.ledger := by
  cases a with
  | mint r' t =>
    simp only [mustStep] at step; split at step
    · cases step
    · cases step; exact List.mem_append_left _ hc
  | cancel k => cases step; exact List.mem_map.mpr ⟨(r, .consumed), hc, rfl⟩
  | send | deliver | captureMust | consume | invoke =>
    exact withLedger_move_consumed (by intro h; cases h) hc step

/-- Inductive multi-step preservation: once consumed, a `must` remains consumed across any trace. -/
theorem consumed_preserved_steps {s s' : MustState} {r : Nat} {steps : List MustAction}
    (h : Conserved s) (hc : (r, Holder.consumed) ∈ s.ledger)
    (run : mustSteps s steps = some s') : Conserved s' ∧ (r, Holder.consumed) ∈ s'.ledger := by
  induction steps generalizing s with
  | nil => cases run; exact ⟨h, hc⟩
  | cons a rest ih =>
    simp only [mustSteps, Option.bind_eq_some_iff] at run
    obtain ⟨sm, hstep, hrest⟩ := run
    exact ih (cancel_preserves_must_conservation h hstep) (consumed_preserved_step hc hstep) hrest

private theorem consumed_blocks_consume {s : MustState} {r t' : Nat}
    (h : Conserved s) (hc : (r, Holder.consumed) ∈ s.ledger) : mustStep s (.consume r t') = none := by
  have gone : (r, Holder.task t') ∉ s.ledger := fun ht => by
    have := ledger_entry_unique (h.1 ▸ h.2) ht hc rfl; cases this
  simp [mustStep, moveEntry, MustState.withLedger, gone]

/-- Consumption is permanently terminal: after any sequence of intervening steps, a consumed `must`
    remains consumed and can never be consumed a second time, by anyone. -/
theorem no_double_consume_after_steps {s s₁ s₂ : MustState} {r t : Nat} {steps : List MustAction}
    (h : Conserved s) (step : mustStep s (.consume r t) = some s₁)
    (run : mustSteps s₁ steps = some s₂) (t' : Nat) : mustStep s₂ (.consume r t') = none := by
  have hc1 : (r, Holder.consumed) ∈ s₁.ledger := by
    simp only [mustStep, moveEntry] at step; split at step
    · rename_i held; cases step; exact List.mem_map.mpr ⟨(r, .task t), held, by simp⟩
    · cases step
  obtain ⟨h2, hc2⟩ := consumed_preserved_steps (cancel_preserves_must_conservation h step) hc1 run
  exact consumed_blocks_consume h2 hc2

/-- Consumption is terminal: a consumed `must` can never be consumed again, by anyone. -/
theorem no_double_consume {s s' : MustState} {r t : Nat} (h : Conserved s)
    (step : mustStep s (.consume r t) = some s') (t' : Nat) : mustStep s' (.consume r t') = none :=
  no_double_consume_after_steps h step (steps := []) rfl t'

end SAL.Phase1
