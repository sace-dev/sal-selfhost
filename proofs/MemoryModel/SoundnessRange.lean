-- Well-formedness preservation for move, shift, swap, and free.
import MemoryModel.SoundnessBasic

namespace SalMemoryModel

theorem wf_move {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {srcId dstId srcStart dstStart count : Nat}
    {res : StepResult Val} (hwf : HeapWF h)
    (hstep : step isPod h (.move srcId dstId srcStart dstStart count) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep; rename_i hcond
  cases hfindSrc : findAlloc h.allocs srcId with
  | none => simp only [hfindSrc] at hstep; cases hstep
  | some srcA =>
    cases hfindDst : findAlloc h.allocs dstId with
    | none => simp only [hfindSrc, hfindDst] at hstep; cases hstep
    | some dstA =>
      simp only [hfindSrc, hfindDst] at hstep; split at hstep
      · cases hread : readFilledRange srcA.slots srcStart count with
        | none => simp only [hread] at hstep; cases hstep
        | some vals =>
          simp only [hread] at hstep; split at hstep
          · rename_i hempty; cases hstep
            have hneSD : srcId ≠ dstId := by intro h; subst h; simp at hcond
            have hwf1 := wf_replace_slots hwf hfindSrc (length_clearRange ..)
              (fun sid hsid => hwf.slotIdsFresh srcA (findAlloc_mem hfindSrc).1 sid (lent_mem_clearRange hsid))
              (fun s hs hsid => by
                rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
                have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfindSrc).1
                  (hxid.trans (hsid.trans (findAlloc_mem hfindSrc).2.symm)); subst hxa
                rw [clearRange_get_out (readFilledRange_ne_lent hread hxget)]; exact hxget)
            have hmem1 : dstA ∈ replaceAlloc h.allocs srcId
                { srcA with slots := clearRange srcA.slots srcStart count } :=
              replaceAlloc_mem_other (findAlloc_mem hfindDst).1
                (by rw [(findAlloc_mem hfindDst).2]; exact Ne.symm hneSD)
            have hfindDst1 : findAlloc (replaceAlloc h.allocs srcId
                { srcA with slots := clearRange srcA.slots srcStart count }) dstId = some dstA := by
              cases hr : findAlloc (replaceAlloc h.allocs srcId
                  { srcA with slots := clearRange srcA.slots srcStart count }) dstId with
              | none =>
                exfalso; have := List.find?_eq_none.mp hr dstA hmem1
                simp [(findAlloc_mem hfindDst).2] at this
              | some y =>
                congr 1; exact unique_alloc hwf1.allocIdsUnique (findAlloc_mem hr).1 hmem1
                  ((findAlloc_mem hr).2.trans (findAlloc_mem hfindDst).2.symm)
            apply wf_replace_slots hwf1 hfindDst1 (length_writeRange ..)
            · intro sid hsid; exact hwf.slotIdsFresh dstA (findAlloc_mem hfindDst).1 sid (lent_mem_writeRange hsid)
            · intro s hs hsid; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
              have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfindDst).1
                (hxid.trans (hsid.trans (findAlloc_mem hfindDst).2.symm)); subst hxa
              rw [writeRange_get_out (by rw [readFilledRange_len hread]; exact rangeAllEmpty_ne_lent hempty hxget)]
              exact hxget
          · cases hstep
      · cases hstep

theorem wf_shift {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id srcStart dstStart count : Nat}
    {res : StepResult Val} (hwf : HeapWF h)
    (hstep : step isPod h (.shift id srcStart dstStart count) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · cases hread : readFilledRange a.slots srcStart count with
      | none => simp only [hread] at hstep; cases hstep
      | some vals =>
        simp only [hread] at hstep; split at hstep
        · rename_i hempty; cases hstep
          apply wf_replace_slots hwf hfind (by rw [length_writeRange, length_clearRange])
          · intro sid hsid; exact hwf.slotIdsFresh a (findAlloc_mem hfind).1 sid (lent_mem_clearRange (lent_mem_writeRange hsid))
          · intro s hs hsid; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
            have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfind).1
              (hxid.trans (hsid.trans (findAlloc_mem hfind).2.symm)); subst hxa
            have hc : (clearRange x.slots srcStart count)[s.index]? = some (.lent s.slotId) := by
              rw [clearRange_get_out (readFilledRange_ne_lent hread hxget)]; exact hxget
            rw [writeRange_get_out (by rw [readFilledRange_len hread]; exact rangeAllEmpty_ne_lent hempty hc)]
            exact hc
        · cases hstep
    · cases hstep

theorem wf_swap {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id left right : Nat} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h (.swap id left right) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · cases hL : a.slots[left]? with
      | none => simp only [hL] at hstep; cases hstep
      | some stL =>
        cases hR : a.slots[right]? with
        | none => simp only [hL, hR] at hstep; cases hstep
        | some stR =>
          simp only [hL, hR] at hstep; cases stL with
          | empty => cases hstep | lent _ => cases hstep
          | filled vL =>
            cases stR with
            | empty => cases hstep | lent _ => cases hstep
            | filled vR =>
              cases hstep; apply wf_replace_slots hwf hfind (by simp [List.length_set])
              · intro sid hsid; rcases mem_set_or hsid with h1 | h1
                · rcases mem_set_or h1 with h2 | h2
                  · exact hwf.slotIdsFresh a (findAlloc_mem hfind).1 sid h2
                  · cases h2
                · cases h1
              · intro s hs hsid; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
                have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfind).1
                  (hxid.trans (hsid.trans (findAlloc_mem hfind).2.symm)); subst hxa
                have hneL : left ≠ s.index := by intro h; subst h; rw [hL] at hxget; cases hxget
                have hneR : right ≠ s.index := by intro h; subst h; rw [hR] at hxget; cases hxget
                rw [List.getElem?_set_ne hneR, List.getElem?_set_ne hneL]; exact hxget
    · cases hstep

end SalMemoryModel
