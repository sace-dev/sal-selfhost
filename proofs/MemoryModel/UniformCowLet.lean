-- Immutability and moved-state monotonicity lemmas for CoW execution.

import MemoryModel.UniformCowFrame

namespace SalUniformSemantics

theorem cowStep_preserves_live_let {s s' : CowStore} {st : Stmt} {x : BindingId} {m : BindingMeta}
    (hwf : CowWF s) (hstep : cowStep s st = some s')
    (hmeta : s.meta_ x = some m) (hlet : m.perm = .let_) :
    (s'.meta_ x = some m ∧ evalLogical s' x = evalLogical s x) ∨
    (s'.meta_ x = some { m with state := .moved } ∧ evalLogical s' x = evalLogical s x) := by
  by_cases hmem : x ∈ stmtTarget st
  · cases st with
    | assign y v =>
      have heq : x = y := by simpa [stmtTarget] using hmem
      subst heq; simp only [cowStep, hmeta] at hstep
      cases hh : s.handle x with | none => simp [hh] at hstep | some h =>
      cases hv : s.heap h with | none => simp [hh, hv] at hstep | some cur =>
      simp [hh, hv, canAccess, hlet] at hstep
    | mutateField y path v =>
      have heq : x = y := by simpa [stmtTarget] using hmem
      subst heq; simp only [cowStep, hmeta] at hstep
      cases hh : s.handle x with | none => simp [hh] at hstep | some h =>
      cases hv : s.heap h with | none => simp [hh, hv] at hstep | some cur =>
      simp [hh, hv, canAccess, hlet] at hstep
    | editCall y path f =>
      have heq : x = y := by simpa [stmtTarget] using hmem
      subst heq; simp only [cowStep, hmeta] at hstep
      cases hh : s.handle x with | none => simp [hh] at hstep | some h =>
      cases hv : s.heap h with | none => simp [hh, hv] at hstep | some cur =>
      simp [hh, hv, canAccess, hlet] at hstep
    | cowCopy src dst perm =>
      have heq : x = dst := by simpa [stmtTarget] using hmem
      subst heq; simp only [cowStep, hmeta] at hstep
      cases hms : s.meta_ src with | none => simp [hms] at hstep | some ms =>
      cases hhs : s.handle src with | none => simp [hms, hhs] at hstep | some hs =>
      simp [hms, hhs] at hstep
    | takeMove src dst perm =>
      simp only [stmtTarget, List.mem_cons, List.not_mem_nil, or_false] at hmem
      rcases hmem with rfl | rfl
      · simp only [cowStep, hmeta] at hstep
        cases hh : s.handle x with | none => simp [hh] at hstep | some h =>
        cases hd : s.meta_ dst with | some _ => simp [hh, hd] at hstep | none =>
        have hne : x ≠ dst := by intro heq; subst heq; rw [hmeta] at hd; cases hd
        simp only [hh, hd] at hstep
        split at hstep
        · cases hstep; right; simp [evalLogical, beq_false_of_ne hne]
        · cases hstep
      · simp only [cowStep, hmeta] at hstep
        cases hms : s.meta_ src with | none => simp [hms] at hstep | some ms =>
        cases hhs : s.handle src with | none => simp [hms, hhs] at hstep | some hs =>
        simp [hms, hhs] at hstep
  · left
    have ⟨hm', hv'⟩ := cowStep_preserves_non_target hwf hstep hmem
    exact ⟨hm'.trans hmeta, hv'⟩

theorem cowStep_moved_stays_moved {s s' : CowStore} {st : Stmt} {x : BindingId} {m : BindingMeta}
    (hstep : cowStep s st = some s') (hmeta : s.meta_ x = some m) (hmoved : m.state = .moved) :
    s'.meta_ x = some m := by
  cases st with
  | assign y _ | mutateField y _ _ | editCall y _ _ =>
    simp only [cowStep] at hstep
    cases hmy : s.meta_ y with | none => simp [hmy] at hstep | some my =>
    cases hh : s.handle y with | none => simp [hmy, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hmy, hh, hv] at hstep | some cur =>
    simp only [hmy, hh, hv] at hstep
    split at hstep
    · cases hstep; unfold cowWriteVal; split <;> exact hmeta
    · cases hstep
  | cowCopy src dst perm =>
    simp only [cowStep] at hstep
    cases hms : s.meta_ src with | none => simp [hms] at hstep | some ms =>
    cases hhs : s.handle src with | none => simp [hms, hhs] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hms, hhs, hd] at hstep | none =>
    have hne : x ≠ dst := by intro heq; subst heq; rw [hmeta] at hd; cases hd
    simp only [hms, hhs, hd] at hstep
    split at hstep
    · cases hstep; simp [beq_false_of_ne hne, hmeta]
    · cases hstep
  | takeMove src dst perm =>
    simp only [cowStep] at hstep
    cases hms : s.meta_ src with | none => simp [hms] at hstep | some ms =>
    cases hhs : s.handle src with | none => simp [hms, hhs] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hms, hhs, hd] at hstep | none =>
    have hned : x ≠ dst := by intro heq; subst heq; rw [hmeta] at hd; cases hd
    simp only [hms, hhs, hd] at hstep
    split at hstep
    · rename_i hcan
      have hnes : x ≠ src := by
        intro heq; subst heq; rw [hmeta] at hms; cases hms; simp [canAccess, hmoved] at hcan
      cases hstep; simp [beq_false_of_ne hned, beq_false_of_ne hnes, hmeta]
    · cases hstep

theorem cowStepMany_moved_stays_moved {s s' : CowStore} {stmts : List Stmt} {x : BindingId} {m : BindingMeta}
    (hrun : cowStepMany s stmts = some s') (hmeta : s.meta_ x = some m) (hmoved : m.state = .moved) :
    s'.meta_ x = some m := by
  induction stmts generalizing s with
  | nil => cases hrun; exact hmeta
  | cons st rest ih =>
    simp only [cowStepMany] at hrun
    cases hs : cowStep s st with
    | none => rw [hs] at hrun; cases hrun
    | some mid => rw [hs] at hrun; exact ih hrun (cowStep_moved_stays_moved hs hmeta hmoved)

end SalUniformSemantics
