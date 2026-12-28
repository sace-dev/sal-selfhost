-- Single-step CoW frame lemma: non-target bindings preserve metadata and logical values.

import MemoryModel.UniformCowWF

namespace SalUniformSemantics

theorem cowStep_preserves_non_target {s s' : CowStore} {st : Stmt} {b : BindingId}
    (hwf : CowWF s) (hstep : cowStep s st = some s') (hnot : b ∉ stmtTarget st) :
    s'.meta_ b = s.meta_ b ∧ evalLogical s' b = evalLogical s b := by
  cases st with
  | assign x v =>
    have hne : b ≠ x := by simpa [stmtTarget] using hnot
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep
      exact ⟨by unfold cowWriteVal; split <;> rfl, by rw [cowWriteVal_evalLogical hwf hh b, beq_false_of_ne hne]; rfl⟩
    · cases hstep
  | mutateField x path v =>
    have hne : b ≠ x := by simpa [stmtTarget] using hnot
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep
      exact ⟨by unfold cowWriteVal; split <;> rfl, by rw [cowWriteVal_evalLogical hwf hh b, beq_false_of_ne hne]; rfl⟩
    · cases hstep
  | editCall x path f =>
    have hne : b ≠ x := by simpa [stmtTarget] using hnot
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep
      exact ⟨by unfold cowWriteVal; split <;> rfl, by rw [cowWriteVal_evalLogical hwf hh b, beq_false_of_ne hne]; rfl⟩
    · cases hstep
  | cowCopy src dst perm =>
    have hne : b ≠ dst := by simpa [stmtTarget] using hnot
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    split at hstep
    · cases hstep; simp [evalLogical, beq_false_of_ne hne]
    · cases hstep
  | takeMove src dst perm =>
    simp only [stmtTarget, List.mem_cons, List.not_mem_nil, or_false, not_or] at hnot
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    split at hstep
    · cases hstep; simp [evalLogical, beq_false_of_ne hnot.2, beq_false_of_ne hnot.1]
    · cases hstep

end SalUniformSemantics
