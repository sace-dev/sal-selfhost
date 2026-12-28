-- Multi-step well-formedness preservation for the linear resource ledger.

import MemoryModel.UniformLedger

namespace SalUniformSemantics

theorem stepResource_set_nonconsumed {l : ResourceLedger} {r : ResourceId} {cur dst : ResourceLoc}
    (hwf : LedgerWF l) (hcur : l.loc r = some cur) (hact : isActiveLoc cur = true)
    (hnc : dst ≠ .consumed) :
    LedgerWF { l with loc := fun id => if id == r then some dst else l.loc id } := by
  intro id
  by_cases heq : id = r
  · subst heq
    have hcur_nc : cur ≠ .consumed := by intro hc; subst hc; simp [isActiveLoc] at hact
    have hzero : l.consumeCount id = 0 := (hwf id).2.2 cur hcur hcur_nc
    refine ⟨by simp, by simp [hnc], fun _ _ _ => hzero⟩
  · simpa [beq_false_of_ne heq] using hwf id

theorem stepResource_preserves_wf {l l' : ResourceLedger} {s : ResourceStep}
    (hwf : LedgerWF l) (hstep : stepResource l s = some l') : LedgerWF l' := by
  cases s with
  | alloc r dst =>
    simp only [stepResource] at hstep
    split at hstep
    · rename_i hcond; cases hstep; intro id
      have ⟨h0, _, _⟩ := hwf id
      by_cases heq : id = r
      · subst heq
        simp only [Bool.and_eq_true, Option.isNone_iff_eq_none] at hcond
        have hnc : dst ≠ .consumed := by intro hc; subst hc; simp [isActiveLoc] at hcond
        refine ⟨by simp, by simp [hnc], fun loc hl _ => by simp at hl; exact h0 hcond.1⟩
      · simpa [beq_false_of_ne heq] using hwf id
    · cases hstep
  | move r dst =>
    simp only [stepResource] at hstep
    cases hcur : l.loc r with | none => simp [hcur] at hstep | some cur =>
    simp only [hcur] at hstep
    split at hstep
    · rename_i hcond; cases hstep
      simp only [Bool.and_eq_true] at hcond
      have hnc : dst ≠ .consumed := by intro hc; subst hc; simp [isActiveLoc] at hcond
      exact stepResource_set_nonconsumed hwf hcur hcond.1 hnc
    · cases hstep
  | consume r =>
    simp only [stepResource] at hstep
    cases hcur : l.loc r with | none => simp [hcur] at hstep | some cur =>
    simp only [hcur] at hstep
    split at hstep
    · rename_i hact; cases hstep; intro id
      by_cases heq : id = r
      · subst heq
        have hcur_nc : cur ≠ .consumed := by intro hc; subst hc; simp [isActiveLoc] at hact
        have hzero : l.consumeCount id = 0 := (hwf id).2.2 cur hcur hcur_nc
        refine ⟨by simp, fun _ => by simp [hzero], fun loc hl hnc => by simp at hl; exact absurd hl.symm hnc⟩
      · simpa [beq_false_of_ne heq] using hwf id
    · cases hstep
  | returnRes r =>
    simp only [stepResource] at hstep
    cases hcur : l.loc r with | none => simp [hcur] at hstep | some cur =>
    simp only [hcur] at hstep
    split at hstep
    · rename_i hact; cases hstep
      exact stepResource_set_nonconsumed hwf hcur hact (by decide)
    · cases hstep
  | transferRes r =>
    simp only [stepResource] at hstep
    cases hcur : l.loc r with | none => simp [hcur] at hstep | some cur =>
    simp only [hcur] at hstep
    split at hstep
    · rename_i hact; cases hstep
      exact stepResource_set_nonconsumed hwf hcur hact (by decide)
    · cases hstep
  | deferUncond r d =>
    simp only [stepResource] at hstep
    cases hcur : l.loc r with | none => simp [hcur] at hstep | some cur =>
    simp only [hcur] at hstep
    split at hstep
    · rename_i hact; cases hstep
      exact stepResource_set_nonconsumed hwf hcur hact (by intro h; cases h)
    · cases hstep

theorem stepResourceMany_preserves_wf {l l' : ResourceLedger} {steps : List ResourceStep}
    (hwf : LedgerWF l) (hrun : stepResourceMany l steps = some l') : LedgerWF l' := by
  induction steps generalizing l with
  | nil => cases hrun; exact hwf
  | cons s rest ih =>
    simp only [stepResourceMany] at hrun
    cases hs : stepResource l s with
    | none => rw [hs] at hrun; cases hrun
    | some mid => rw [hs] at hrun; exact ih (stepResource_preserves_wf hwf hs) hrun

end SalUniformSemantics
