-- CoW-to-eager refinement, disjoint-path commutativity, and closure-frame helpers.

import MemoryModel.UniformEager
import MemoryModel.UniformCowLet

namespace SalUniformSemantics

theorem cowStep_refines_eager {s s' : CowStore} {st : Stmt}
    (hwf : CowWF s) (hstep : cowStep s st = some s') :
    eagerStep (toEager s) st = some (toEager s') := by
  cases st with
  | assign x v =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · rename_i hcan; cases hstep
      simp only [eagerStep, toEager, evalLogical, hm, hh, hv, hcan, ↓reduceIte]
      exact congrArg some (cowWriteVal_toEager hwf hm hh).symm
    · cases hstep
  | mutateField x path v =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · rename_i hcan; cases hstep
      simp only [eagerStep, toEager, evalLogical, hm, hh, hv, hcan, ↓reduceIte]
      exact congrArg some (cowWriteVal_toEager hwf hm hh).symm
    · cases hstep
  | editCall x path f =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · rename_i hcan; cases hstep
      simp only [eagerStep, toEager, evalLogical, hm, hh, hv, hcan, ↓reduceIte]
      exact congrArg some (cowWriteVal_toEager hwf hm hh).symm
    · cases hstep
  | cowCopy src dst perm =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    have hvalSome := (hwf.handlesValid src h hh).2
    cases hv : s.heap h with
    | none => rw [hv] at hvalSome; cases hvalSome
    | some v =>
      split at hstep
      · rename_i hcan; cases hstep
        simp only [eagerStep, toEager, evalLogical, hm, hh, hv, hd, hcan, ↓reduceIte]
        apply congrArg some; funext b
        by_cases hbd : b = dst
        · subst hbd; simp [toEager, evalLogical, hv]
        · simp [toEager, evalLogical, beq_false_of_ne hbd]
      · cases hstep
  | takeMove src dst perm =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    have hvalSome := (hwf.handlesValid src h hh).2
    cases hv : s.heap h with
    | none => rw [hv] at hvalSome; cases hvalSome
    | some v =>
      split at hstep
      · rename_i hcan; cases hstep
        simp only [eagerStep, toEager, evalLogical, hm, hh, hv, hd, hcan, ↓reduceIte]
        apply congrArg some; funext b
        by_cases hbd : b = dst
        · subst hbd; simp [toEager, evalLogical, hv]
        · by_cases hbs : b = src
          · subst hbs; simp [toEager, evalLogical, beq_false_of_ne hbd, hh, hv]
          · simp [toEager, evalLogical, beq_false_of_ne hbd, beq_false_of_ne hbs]
      · cases hstep

theorem installCaptures_preserves {pairs : List (BindingId × BindingId)} {st st' : CowStore} {callerId : BindingId}
    (hwf : CowWF st) (hne : ∀ p ∈ pairs, p.2 ≠ callerId) (hrun : installCaptures st pairs = some st') :
    CowWF st' ∧ st'.meta_ callerId = st.meta_ callerId ∧ evalLogical st' callerId = evalLogical st callerId := by
  induction pairs generalizing st with
  | nil => cases hrun; exact ⟨hwf, rfl, rfl⟩
  | cons p rest ih =>
    simp only [installCaptures] at hrun
    cases hs : cowStep st (.cowCopy p.1 p.2 .let_) with
    | none => rw [hs] at hrun; cases hrun
    | some mid =>
      rw [hs] at hrun
      have hnot : callerId ∉ stmtTarget (.cowCopy p.1 p.2 .let_) := by
        simpa [stmtTarget] using Ne.symm (hne p List.mem_cons_self)
      have ⟨hm1, hv1⟩ := cowStep_preserves_non_target hwf hs hnot
      have ⟨hwf', hm2, hv2⟩ := ih (cowStep_preserves_wf hwf hs)
        (fun q hq => hne q (List.mem_cons_of_mem p hq)) hrun
      exact ⟨hwf', hm2.trans hm1, hv2.trans hv1⟩

theorem cowStepMany_preserves_non_target {stmts : List Stmt} {st st' : CowStore} {callerId : BindingId}
    (hwf : CowWF st) (hnot : ∀ stmt ∈ stmts, callerId ∉ stmtTarget stmt) (hrun : cowStepMany st stmts = some st') :
    st'.meta_ callerId = st.meta_ callerId ∧ evalLogical st' callerId = evalLogical st callerId := by
  induction stmts generalizing st with
  | nil => cases hrun; exact ⟨rfl, rfl⟩
  | cons stmt rest ih =>
    simp only [cowStepMany] at hrun
    cases hs : cowStep st stmt with
    | none => rw [hs] at hrun; cases hrun
    | some mid =>
      rw [hs] at hrun
      have ⟨hm1, hv1⟩ := cowStep_preserves_non_target hwf hs (hnot stmt List.mem_cons_self)
      have ⟨hm2, hv2⟩ := ih (cowStep_preserves_wf hwf hs)
        (fun q hq => hnot q (List.mem_cons_of_mem stmt hq)) hrun
      exact ⟨hm2.trans hm1, hv2.trans hv1⟩

end SalUniformSemantics
