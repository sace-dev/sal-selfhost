-- Multi-step obligation trace soundness: unhandled Results cannot vanish on normal exit.

import MemoryModel.UniformObligProofs

namespace SalUniformSemantics

theorem result_stays_until_discharged {st stEnd : ObligState} {e : ResultEntry} {trace : List ObligStep}
    (hmem : e ∈ st.resultObligs) (hrun : stepObligMany st trace = some stEnd)
    (hno : ¬ resultDischargedInTrace e.id trace) : e ∈ stEnd.resultObligs := by
  induction trace generalizing st with
  | nil => cases hrun; exact hmem
  | cons s rest ih =>
    simp only [stepObligMany] at hrun
    cases hs : stepOblig st s with
    | none => rw [hs] at hrun; cases hrun
    | some mid =>
      rw [hs] at hrun
      have hnoRest : ¬ resultDischargedInTrace e.id rest := by
        rintro (⟨how, h⟩ | h)
        · exact hno (Or.inl ⟨how, List.mem_cons_of_mem s h⟩)
        · exact hno (Or.inr (List.mem_cons_of_mem s h))
      apply ih _ hrun hnoRest
      cases s with
      | produceResult payload =>
        cases payload <;> simp only [stepOblig] at hs
        · cases hs; exact List.mem_cons_of_mem _ hmem
        · split at hs; · cases hs
          · cases hs; exact List.mem_cons_of_mem _ hmem
      | handleResult rid how =>
        have hne : e.id ≠ rid := fun heq => hno (Or.inl ⟨how, heq ▸ List.mem_cons_self⟩)
        simp only [stepOblig] at hs
        cases hf : st.resultObligs.find? (fun x => x.id == rid) with
        | none => rw [hf] at hs; cases hs
        | some entry =>
          rw [hf] at hs; dsimp only at hs; split at hs
          · cases hs
          · cases hs; exact List.mem_filter.mpr ⟨hmem, bne_iff_ne.mpr hne⟩
      | ignoreResult rid =>
        have hne : e.id ≠ rid := fun heq => hno (Or.inr (heq ▸ List.mem_cons_self))
        simp only [stepOblig] at hs
        cases hf : st.resultObligs.find? (fun x => x.id == rid) with
        | none => rw [hf] at hs; cases hs
        | some entry =>
          rw [hf] at hs; dsimp only at hs; split at hs
          · cases hs
          · cases hs; exact List.mem_filter.mpr ⟨hmem, bne_iff_ne.mpr hne⟩
      | consumeMust res =>
        simp only [stepOblig] at hs; split at hs
        · cases hs; exact hmem
        · cases hs

theorem handled_result_on_normal_exit_aux
    {st st1 stEnd : ObligState} {payload : Option ResourceId} {trace : List ObligStep}
    (hprod : stepOblig st (.produceResult payload) = some st1)
    (hrun : stepObligMany st1 trace = some stEnd)
    (hexit : stEnd.resultObligs = []) :
    resultDischargedInTrace st.nextResultId trace := by
  apply Classical.byContradiction; intro hno
  have hmem0 : ⟨st.nextResultId, payload⟩ ∈ st1.resultObligs := by
    cases payload <;> simp only [stepOblig] at hprod
    · cases hprod; exact List.mem_cons_self
    · split at hprod; · cases hprod
      · cases hprod; exact List.mem_cons_self
  have hmem := result_stays_until_discharged hmem0 hrun hno
  rw [hexit] at hmem; cases hmem

end SalUniformSemantics
