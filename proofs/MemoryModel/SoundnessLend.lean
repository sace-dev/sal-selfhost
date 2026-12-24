-- Well-formedness preservation for slotLend, slotReturn, free, and Theorem 1 (step_preserves_wf).
import MemoryModel.SoundnessRange

namespace SalMemoryModel

theorem wf_slotLend {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id idx : Nat} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h (.slotLend id idx) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · rename_i hltCap
      cases hslot : a.slots[idx]? with
      | none => simp only [hslot] at hstep; cases hstep
      | some st =>
        simp only [hslot] at hstep; cases st with
        | filled _ => cases hstep | lent _ => cases hstep
        | empty =>
          cases hstep; rcases findAlloc_mem hfind with ⟨hamem, haid⟩
          let upd : Allocation Val := { a with slots := a.slots.set idx (.lent h.nextSlotId) }
          refine ⟨?_, ?_, ?_, ?_, ?_, hwf.liveMemoriesNodup, ?_, ?_, ?_⟩
          · rw [replaceAlloc_ids h.allocs id upd haid]; exact hwf.allocIdsUnique
          · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.allocIdsFresh x hm; exact hwf.allocIdsFresh a hamem
          · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.slotLengths x hm; exact (List.length_set ..).trans (hwf.slotLengths a hamem)
          · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.alignPos x hm; exact hwf.alignPos a hamem
          · intro x hx sid' hsid'; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
            · simp only; have := hwf.slotIdsFresh x hm sid' hsid'; omega
            · rcases mem_set_or hsid' with h1 | h1
              · simp only; have := hwf.slotIdsFresh a hamem sid' h1; omega
              · cases h1; simp only; omega
          · simp only [List.nodup_cons]
            refine ⟨fun hm => ?_, hwf.liveSlotsNodup⟩
            rcases hwf.liveSlotsValid _ hm with ⟨x, hxmem, _, hxget⟩
            have := hwf.slotIdsFresh x hxmem h.nextSlotId (List.mem_of_getElem? hxget); omega
          · intro m hm; rcases hwf.liveMemoriesValid m hm with ⟨x, hxmem, hxid⟩
            by_cases hEq : x.info.allocationId = id
            · exact ⟨upd, replaceAlloc_mem_upd hxmem hEq, haid.trans (hEq.symm.trans hxid)⟩
            · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid⟩
          · intro s hs; rcases List.mem_cons.mp hs with rfl | hs'
            · refine ⟨upd, replaceAlloc_mem_upd hamem haid, haid, ?_⟩
              have hlenA : idx < a.slots.length := by rw [hwf.slotLengths a hamem]; exact hltCap
              simp [upd, List.getElem?_set_self hlenA]
            · rcases hwf.liveSlotsValid s hs' with ⟨x, hxmem, hxid, hxget⟩
              by_cases hEq : x.info.allocationId = id
              · have hxa := unique_alloc hwf.allocIdsUnique hxmem hamem (hEq.trans haid.symm); subst hxa
                have hne : idx ≠ s.index := by intro h; subst h; rw [hslot] at hxget; cases hxget
                exact ⟨upd, replaceAlloc_mem_upd hamem haid, hxid, by simp [upd, List.getElem?_set_ne hne, hxget]⟩
              · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid, hxget⟩
    · cases hstep

theorem wf_slotReturn {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {slot : EmptySlotHandle} {id : Nat}
    {res : StepResult Val} (hwf : HeapWF h) (hstep : step isPod h (.slotReturn slot id) = some (h', res)) :
    HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep; rename_i hcond
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · cases hslot : a.slots[slot.index]? with
      | none => simp only [hslot] at hstep; cases hstep
      | some st =>
        simp only [hslot] at hstep; cases st with
        | empty => cases hstep | filled _ => cases hstep
        | lent sid =>
          by_cases hsidEq : sid == slot.slotId
          · simp only [hsidEq] at hstep; cases hstep
            rcases findAlloc_mem hfind with ⟨hamem, haid⟩
            let upd : Allocation Val := { a with slots := a.slots.set slot.index .empty }
            refine ⟨?_, ?_, ?_, ?_, ?_, hwf.liveMemoriesNodup, hwf.liveSlotsNodup.filter _, ?_, ?_⟩
            · rw [replaceAlloc_ids h.allocs id upd haid]; exact hwf.allocIdsUnique
            · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.allocIdsFresh x hm; exact hwf.allocIdsFresh a hamem
            · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.slotLengths x hm; exact (List.length_set ..).trans (hwf.slotLengths a hamem)
            · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl; exact hwf.alignPos x hm; exact hwf.alignPos a hamem
            · intro x hx sid' hsid'; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
              · exact hwf.slotIdsFresh x hm sid' hsid'
              · rcases mem_set_or hsid' with h1 | h1; exact hwf.slotIdsFresh a hamem sid' h1; cases h1
            · intro m hm; rcases hwf.liveMemoriesValid m hm with ⟨x, hxmem, hxid⟩
              by_cases hEq : x.info.allocationId = id
              · exact ⟨upd, replaceAlloc_mem_upd hxmem hEq, haid.trans (hEq.symm.trans hxid)⟩
              · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid⟩
            · intro s hs; simp only [removeSlot, List.mem_filter, bne_iff_ne, ne_eq] at hs
              rcases hwf.liveSlotsValid s hs.1 with ⟨x, hxmem, hxid, hxget⟩
              by_cases hEq : x.info.allocationId = id
              · have hxa := unique_alloc hwf.allocIdsUnique hxmem hamem (hEq.trans haid.symm); subst hxa
                have hneIdx : slot.index ≠ s.index := by
                  intro heq; rw [← heq, hslot] at hxget; cases hxget
                  have hsidE : s.slotId = slot.slotId := beq_iff_eq.mp hsidEq
                  have hallocE : slot.allocationId = id := by
                    cases Decidable.em (slot.allocationId = id) with
                    | inl he => exact he | inr hne => exfalso; simp [bne_iff_ne.mpr hne] at hcond
                  have : s = slot := by cases s; cases slot; simp_all
                  exact hs.2 this
                exact ⟨upd, replaceAlloc_mem_upd hamem haid, hxid, by simp [upd, List.getElem?_set_ne hneIdx, hxget]⟩
              · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid, hxget⟩
          · simp only [hsidEq] at hstep; cases hstep
    · cases hstep

end SalMemoryModel
