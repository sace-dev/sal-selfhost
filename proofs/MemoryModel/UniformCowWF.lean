-- Single-step CoW heap well-formedness preservation.

import MemoryModel.UniformEffects
import MemoryModel.UniformCowWrite

namespace SalUniformSemantics

theorem cowStep_preserves_wf {s s' : CowStore} {st : Stmt}
    (hwf : CowWF s) (hstep : cowStep s st = some s') : CowWF s' := by
  cases st with
  | assign x v =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep; exact cowWriteVal_preserves_wf hwf hh
    · cases hstep
  | mutateField x path v =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep; exact cowWriteVal_preserves_wf hwf hh
    · cases hstep
  | editCall x path f =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ x with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle x with | none => simp [hm, hh] at hstep | some h =>
    cases hv : s.heap h with | none => simp [hm, hh, hv] at hstep | some cur =>
    simp only [hm, hh, hv] at hstep
    split at hstep
    · cases hstep; exact cowWriteVal_preserves_wf hwf hh
    · cases hstep
  | cowCopy src dst perm =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    split at hstep
    · cases hstep
      refine ⟨?_, hwf.nextFresh, ?_, ?_⟩
      · intro b
        by_cases hbd : b = dst
        · subst hbd; simp
        · simp [beq_false_of_ne hbd, hwf.metaIffHandle b]
      · intro b hid hbh
        by_cases hbd : b = dst
        · subst hbd; simp at hbh; subst hbh; exact hwf.handlesValid src h hh
        · simp [beq_false_of_ne hbd] at hbh; exact hwf.handlesValid b hid hbh
      · intro hid huniq b1 b2 hb1 hb2
        have hne : hid ≠ h := by intro heq; subst heq; simp at huniq
        simp [beq_false_of_ne hne] at huniq
        have h1ne : b1 ≠ dst := by intro heq; subst heq; simp at hb1; exact hne hb1.symm
        have h2ne : b2 ≠ dst := by intro heq; subst heq; simp at hb2; exact hne hb2.symm
        simp [beq_false_of_ne h1ne] at hb1; simp [beq_false_of_ne h2ne] at hb2
        exact hwf.uniqueSound hid huniq b1 b2 hb1 hb2
    · cases hstep
  | takeMove src dst perm =>
    simp only [cowStep] at hstep
    cases hm : s.meta_ src with | none => simp [hm] at hstep | some m =>
    cases hh : s.handle src with | none => simp [hm, hh] at hstep | some h =>
    cases hd : s.meta_ dst with | some _ => simp [hm, hh, hd] at hstep | none =>
    simp only [hm, hh, hd] at hstep
    split at hstep
    · cases hstep
      refine ⟨?_, hwf.nextFresh, ?_, ?_⟩
      · intro b
        by_cases hbd : b = dst
        · subst hbd; simp
        · by_cases hbs : b = src
          · subst hbs; simp [beq_false_of_ne hbd, hh]
          · simp [beq_false_of_ne hbd, beq_false_of_ne hbs, hwf.metaIffHandle b]
      · intro b hid hbh
        by_cases hbd : b = dst
        · subst hbd; simp at hbh; subst hbh; exact hwf.handlesValid src h hh
        · simp [beq_false_of_ne hbd] at hbh; exact hwf.handlesValid b hid hbh
      · intro hid huniq b1 b2 hb1 hb2
        have hne : hid ≠ h := by intro heq; subst heq; simp at huniq
        simp [beq_false_of_ne hne] at huniq
        have h1ne : b1 ≠ dst := by intro heq; subst heq; simp at hb1; exact hne hb1.symm
        have h2ne : b2 ≠ dst := by intro heq; subst heq; simp at hb2; exact hne hb2.symm
        simp [beq_false_of_ne h1ne] at hb1; simp [beq_false_of_ne h2ne] at hb2
        exact hwf.uniqueSound hid huniq b1 b2 hb1 hb2
    · cases hstep

end SalUniformSemantics
