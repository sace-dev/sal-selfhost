-- Well-formedness preservation for free and combined Theorem 1 (step_preserves_wf).
import MemoryModel.SoundnessLend

namespace SalMemoryModel

theorem wf_free {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id : Nat} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h (.free id) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep; cases hstep
    rename_i hcond; cases hstep; rcases findAlloc_mem hfind with ⟨hamem, haid⟩
    refine ⟨?_, ?_, ?_, ?_, ?_, hwf.liveMemoriesNodup.filter _, hwf.liveSlotsNodup, ?_, ?_⟩
    · have hsub : (removeAlloc h.allocs id).map (·.info.allocationId) =
          (h.allocs.map (·.info.allocationId)).filter (· != id) := by
        induction h.allocs with
        | nil => rfl
        | cons x rest ih => simp only [removeAlloc, List.filter_cons, List.map_cons] at ih ⊢; by_cases h1 : x.info.allocationId != id <;> simp [h1, ih]
      rw [hsub]; exact hwf.allocIdsUnique.filter _
    · intro x hx; exact hwf.allocIdsFresh x (List.mem_filter.mp hx).1
    · intro x hx; exact hwf.slotLengths x (List.mem_filter.mp hx).1
    · intro x hx; exact hwf.alignPos x (List.mem_filter.mp hx).1
    · intro x hx sid hsid; exact hwf.slotIdsFresh x (List.mem_filter.mp hx).1 sid hsid
    · intro m hm; simp only [removeMem, List.mem_filter, bne_iff_ne, ne_eq] at hm
      rcases hwf.liveMemoriesValid m hm.1 with ⟨x, hxmem, hxid⟩
      exact ⟨x, List.mem_filter.mpr ⟨hxmem, by simp [hxid, hm.2]⟩, hxid⟩
    · intro s hs; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
      have hne : x.info.allocationId ≠ id := by
        intro heq; have hxa := unique_alloc hwf.allocIdsUnique hxmem hamem (heq.trans haid.symm); subst hxa
        have hany : hasLentSlot x.slots = true := List.any_eq_true.mpr ⟨.lent s.slotId, List.mem_of_getElem? hxget, rfl⟩
        simp [hany] at hcond
      exact ⟨x, List.mem_filter.mpr ⟨hxmem, by simp [hne]⟩, hxid, hxget⟩

-- THEOREM 1: RULE SOUNDNESS
theorem step_preserves_wf {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {op : Op Val} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h op = some (h', res)) : HeapWF h' := by
  cases op with
  | allocate _ _ _ => exact wf_allocate hwf hstep
  | read _ _ =>
    simp only [step] at hstep
    repeat (split at hstep <;> try cases hstep)
    exact hwf
  | write _ _ _ => exact wf_write hwf hstep
  | take _ _ => exact wf_take hwf hstep
  | move _ _ _ _ _ => exact wf_move hwf hstep
  | shift _ _ _ _ => exact wf_shift hwf hstep
  | swap _ _ _ => exact wf_swap hwf hstep
  | slotLend _ _ => exact wf_slotLend hwf hstep
  | slotReturn _ _ => exact wf_slotReturn hwf hstep
  | free _ => exact wf_free hwf hstep
  | forget id =>
    simp only [step] at hstep; split at hstep; cases hstep; cases hstep
    exact ⟨hwf.allocIdsUnique, hwf.allocIdsFresh, hwf.slotLengths, hwf.alignPos,
      hwf.slotIdsFresh, hwf.liveMemoriesNodup.filter _, hwf.liveSlotsNodup,
      fun m hm => hwf.liveMemoriesValid m (List.mem_filter.mp hm).1, hwf.liveSlotsValid⟩

end SalMemoryModel
