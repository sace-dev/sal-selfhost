-- Proofs of Result freshness, linear-payload coupling, ignore rejection, and discharge soundness.

import MemoryModel.UniformOblig

namespace SalUniformSemantics

theorem stepOblig_preserves_wf {st st' : ObligState} {s : ObligStep}
    (hwf : ObligWF st) (hstep : stepOblig st s = some st') : ObligWF st' := by
  rcases hwf with ⟨hlt, hnodup, hmust⟩
  cases s with
  | produceResult payload =>
    cases payload with
    | none =>
      simp only [stepOblig, Option.some.injEq] at hstep; subst hstep
      refine ⟨?_, ?_, hmust⟩
      · intro e he; rcases List.mem_cons.mp he with rfl | hrest
        · exact Nat.lt_succ_self _
        · exact Nat.lt_succ_of_lt (hlt e hrest)
      · simp only [List.map_cons, List.nodup_cons, List.mem_map]
        exact ⟨fun ⟨e, he, hid⟩ => Nat.lt_irrefl _ (hid ▸ hlt e he), hnodup⟩
    | some res =>
      simp only [stepOblig] at hstep; split at hstep
      · cases hstep
      · rename_i hnot; simp only [Option.some.injEq] at hstep; subst hstep
        refine ⟨?_, ?_, ?_⟩
        · intro e he; rcases List.mem_cons.mp he with rfl | hrest
          · exact Nat.lt_succ_self _
          · exact Nat.lt_succ_of_lt (hlt e hrest)
        · simp only [List.map_cons, List.nodup_cons, List.mem_map]
          exact ⟨fun ⟨e, he, hid⟩ => Nat.lt_irrefl _ (hid ▸ hlt e he), hnodup⟩
        · rw [List.nodup_cons]
          exact ⟨fun hmem => hnot (List.contains_iff_mem.mpr hmem), hmust⟩
  | handleResult rid how =>
    simp only [stepOblig] at hstep
    cases hf : st.resultObligs.find? (fun e => e.id == rid) with
    | none => rw [hf] at hstep; cases hstep
    | some entry =>
      rw [hf] at hstep; dsimp only at hstep; split at hstep
      · cases hstep
      · simp only [Option.some.injEq] at hstep; subst hstep
        exact ⟨fun e he => hlt e (List.mem_filter.mp he).1, filter_map_nodup _ _ hnodup, hmust⟩
  | ignoreResult rid =>
    simp only [stepOblig] at hstep
    cases hf : st.resultObligs.find? (fun e => e.id == rid) with
    | none => rw [hf] at hstep; cases hstep
    | some entry =>
      rw [hf] at hstep; dsimp only at hstep; split at hstep
      · cases hstep
      · simp only [Option.some.injEq] at hstep; subst hstep
        exact ⟨fun e he => hlt e (List.mem_filter.mp he).1, filter_map_nodup _ _ hnodup, hmust⟩
  | consumeMust res =>
    simp only [stepOblig] at hstep; split at hstep
    · simp only [Option.some.injEq] at hstep; subst hstep
      exact ⟨hlt, hnodup, hmust.filter _⟩
    · cases hstep

theorem fresh_results_distinct_aux {st st1 st2 : ObligState} {p1 p2 : Option ResourceId}
    (h1 : stepOblig st (.produceResult p1) = some st1)
    (h2 : stepOblig st1 (.produceResult p2) = some st2) :
    st.nextResultId ≠ st1.nextResultId ∧
    (∀ how st3, stepOblig st2 (.handleResult st.nextResultId how) = some st3 →
      ⟨st1.nextResultId, p2⟩ ∈ st3.resultObligs) ∧
    (∀ how st3, stepOblig st2 (.handleResult st1.nextResultId how) = some st3 →
      ⟨st.nextResultId, p1⟩ ∈ st3.resultObligs) := by
  have hs1 : st1.nextResultId = st.nextResultId + 1 ∧ ⟨st.nextResultId, p1⟩ ∈ st1.resultObligs := by
    cases p1 <;> simp only [stepOblig] at h1
    · cases h1; exact ⟨rfl, List.mem_cons_self⟩
    · split at h1; · cases h1
      · cases h1; exact ⟨rfl, List.mem_cons_self⟩
  have hs2 : ⟨st1.nextResultId, p2⟩ ∈ st2.resultObligs ∧ ⟨st.nextResultId, p1⟩ ∈ st2.resultObligs := by
    cases p2 <;> simp only [stepOblig] at h2
    · cases h2; exact ⟨List.mem_cons_self, List.mem_cons_of_mem _ hs1.2⟩
    · split at h2; · cases h2
      · cases h2; exact ⟨List.mem_cons_self, List.mem_cons_of_mem _ hs1.2⟩
  have hne : st.nextResultId ≠ st1.nextResultId := by rw [hs1.1]; exact Nat.ne_of_lt (Nat.lt_succ_self _)
  refine ⟨hne, ?_, ?_⟩
  · intro how st3 h3
    simp only [stepOblig] at h3
    cases hf : st2.resultObligs.find? (fun e => e.id == st.nextResultId) with
    | none => rw [hf] at h3; cases h3
    | some entry =>
      rw [hf] at h3; dsimp only at h3; split at h3
      · cases h3
      · cases h3; exact List.mem_filter.mpr ⟨hs2.1, bne_iff_ne.mpr hne.symm⟩
  · intro how st3 h3
    simp only [stepOblig] at h3
    cases hf : st2.resultObligs.find? (fun e => e.id == st1.nextResultId) with
    | none => rw [hf] at h3; cases h3
    | some entry =>
      rw [hf] at h3; dsimp only at h3; split at h3
      · cases h3
      · cases h3; exact List.mem_filter.mpr ⟨hs2.2, bne_iff_ne.mpr hne⟩

theorem ignore_rejects_linear_aux {st : ObligState} {rid : ResultId} {r : ResourceId}
    (hwf : ObligWF st) (hmem : ⟨rid, some r⟩ ∈ st.resultObligs) :
    stepOblig st (.ignoreResult rid) = none ∧
    ∀ st1, stepOblig st (.consumeMust r) = some st1 → stepOblig st1 (.ignoreResult rid) = none := by
  have hfind := find_result_of_mem hwf.2.1 hmem
  refine ⟨by simp [stepOblig, hfind], ?_⟩
  intro st1 hcons
  simp only [stepOblig] at hcons; split at hcons
  · cases hcons; simp [stepOblig, hfind]
  · cases hcons

theorem handle_linear_preserves_must_aux {st st' : ObligState} {rid : ResultId} {r : ResourceId}
    {how : HandleKind} (hwf : ObligWF st) (hmem : ⟨rid, some r⟩ ∈ st.resultObligs)
    (hmust : r ∈ st.mustObligs) (hstep : stepOblig st (.handleResult rid how) = some st') :
    how ≠ .explicitDiscard ∧
    (∀ e ∈ st'.resultObligs, e.id ≠ rid) ∧
    (∀ e ∈ st.resultObligs, e.id ≠ rid → e ∈ st'.resultObligs) ∧
    r ∈ st'.mustObligs := by
  have hfind := find_result_of_mem hwf.2.1 hmem
  simp only [stepOblig, hfind] at hstep; split at hstep
  · cases hstep
  · rename_i hnot; cases hstep
    refine ⟨by intro h; subst h; simp at hnot, ?_, ?_, hmust⟩
    · intro e he; exact bne_iff_ne.mp (List.mem_filter.mp he).2
    · intro e he hne; exact List.mem_filter.mpr ⟨he, bne_iff_ne.mpr hne⟩

end SalUniformSemantics
