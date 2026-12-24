-- Well-formedness preservation for allocate, read, write, take, swap, and forget.
import MemoryModel.AllocLemmas

namespace SalMemoryModel

theorem wf_replace_slots {Val : Type} {h : HeapState Val} (hwf : HeapWF h)
    {id : Nat} {a : Allocation Val} {newSlots : List (SlotState Val)}
    (hfind : findAlloc h.allocs id = some a) (hlen : newSlots.length = a.slots.length)
    (hlentFresh : ∀ sid, SlotState.lent sid ∈ newSlots → sid < h.nextSlotId)
    (hlentPres : ∀ s ∈ h.liveSlots, s.allocationId = id → newSlots[s.index]? = some (.lent s.slotId)) :
    HeapWF { h with allocs := replaceAlloc h.allocs id { a with slots := newSlots } } := by
  rcases findAlloc_mem hfind with ⟨hamem, haid⟩
  let upd : Allocation Val := { a with slots := newSlots }
  refine ⟨?_, ?_, ?_, ?_, ?_, hwf.liveMemoriesNodup, hwf.liveSlotsNodup, ?_, ?_⟩
  · rw [replaceAlloc_ids h.allocs id upd haid]; exact hwf.allocIdsUnique
  · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
    · exact hwf.allocIdsFresh x hm
    · exact hwf.allocIdsFresh a hamem
  · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
    · exact hwf.slotLengths x hm
    · exact hlen.trans (hwf.slotLengths a hamem)
  · intro x hx; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
    · exact hwf.alignPos x hm
    · exact hwf.alignPos a hamem
  · intro x hx sid hsid; rcases mem_replaceAlloc hx with ⟨hm, _⟩ | rfl
    · exact hwf.slotIdsFresh x hm sid hsid
    · exact hlentFresh sid hsid
  · intro m hm; rcases hwf.liveMemoriesValid m hm with ⟨x, hxmem, hxid⟩
    by_cases hEq : x.info.allocationId = id
    · exact ⟨upd, replaceAlloc_mem_upd hxmem hEq, haid.trans (hEq.symm.trans hxid)⟩
    · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid⟩
  · intro s hs; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
    by_cases hEq : x.info.allocationId = id
    · exact ⟨upd, replaceAlloc_mem_upd hxmem hEq, haid.trans (hEq.symm.trans hxid),
             hlentPres s hs (hxid.symm.trans hEq)⟩
    · exact ⟨x, replaceAlloc_mem_other hxmem hEq, hxid, hxget⟩

theorem wf_allocate {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {cap align : Nat} {origin : Origin}
    {res : StepResult Val} (hwf : HeapWF h) (hstep : step isPod h (.allocate cap align origin) = some (h', res)) :
    HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  rename_i halign; cases hstep
  have hpos : 0 < align := Nat.pos_of_ne_zero (by simpa using halign)
  refine ⟨?_, ?_, ?_, ?_, ?_, ?_, hwf.liveSlotsNodup, ?_, ?_⟩
  · simp only [List.map_cons, List.nodup_cons]
    refine ⟨fun hm => ?_, hwf.allocIdsUnique⟩
    rcases List.mem_map.mp hm with ⟨a, ha, heq⟩; have := hwf.allocIdsFresh a ha; omega
  · intro a ha; rcases List.mem_cons.mp ha with rfl | ha'
    · simp
    · simp only; have := hwf.allocIdsFresh a ha'; omega
  · intro a ha; rcases List.mem_cons.mp ha with rfl | ha'; simp; exact hwf.slotLengths a ha'
  · intro a ha; rcases List.mem_cons.mp ha with rfl | ha'; exact hpos; exact hwf.alignPos a ha'
  · intro a ha sid hsid; rcases List.mem_cons.mp ha with rfl | ha'
    · simp only [List.mem_replicate] at hsid; cases hsid.2
    · exact hwf.slotIdsFresh a ha' sid hsid
  · simp only [List.nodup_cons]
    refine ⟨fun hm => ?_, hwf.liveMemoriesNodup⟩
    rcases hwf.liveMemoriesValid _ hm with ⟨a, ha, heq⟩; simp only at heq; have := hwf.allocIdsFresh a ha; omega
  · intro m hm; rcases List.mem_cons.mp hm with rfl | hm'
    · exact ⟨_, List.mem_cons_self, rfl⟩
    · rcases hwf.liveMemoriesValid m hm' with ⟨a, ha, heq⟩; exact ⟨a, List.mem_cons_of_mem _ ha, heq⟩
  · intro s hs; rcases hwf.liveSlotsValid s hs with ⟨a, ha, heq, hget⟩
    exact ⟨a, List.mem_cons_of_mem _ ha, heq, hget⟩

theorem wf_write {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id idx : Nat} {v : Val} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h (.write id idx v) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · cases hslot : a.slots[idx]? with
      | none => simp only [hslot] at hstep; cases hstep
      | some st =>
        simp only [hslot] at hstep; cases st with
        | filled _ => cases hstep | lent _ => cases hstep
        | empty =>
          cases hstep; apply wf_replace_slots hwf hfind (List.length_set ..)
          · intro sid hsid; rcases mem_set_or hsid with h1 | h1
            · exact hwf.slotIdsFresh a (findAlloc_mem hfind).1 sid h1
            · cases h1
          · intro s hs hsid; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
            have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfind).1
              (hxid.trans (hsid.trans (findAlloc_mem hfind).2.symm)); subst hxa
            have hne : idx ≠ s.index := by intro h; subst h; rw [hslot] at hxget; cases hxget
            rw [List.getElem?_set_ne hne]; exact hxget
    · cases hstep

theorem wf_take {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id idx : Nat} {res : StepResult Val}
    (hwf : HeapWF h) (hstep : step isPod h (.take id idx) = some (h', res)) : HeapWF h' := by
  simp only [step] at hstep; split at hstep; cases hstep
  cases hfind : findAlloc h.allocs id with
  | none => simp only [hfind] at hstep; cases hstep
  | some a =>
    simp only [hfind] at hstep; split at hstep
    · cases hslot : a.slots[idx]? with
      | none => simp only [hslot] at hstep; cases hstep
      | some st =>
        simp only [hslot] at hstep; cases st with
        | empty => cases hstep | lent _ => cases hstep
        | filled v =>
          cases hstep; apply wf_replace_slots hwf hfind (List.length_set ..)
          · intro sid hsid; rcases mem_set_or hsid with h1 | h1
            · exact hwf.slotIdsFresh a (findAlloc_mem hfind).1 sid h1
            · cases h1
          · intro s hs hsid; rcases hwf.liveSlotsValid s hs with ⟨x, hxmem, hxid, hxget⟩
            have hxa := unique_alloc hwf.allocIdsUnique hxmem (findAlloc_mem hfind).1
              (hxid.trans (hsid.trans (findAlloc_mem hfind).2.symm)); subst hxa
            have hne : idx ≠ s.index := by intro h; subst h; rw [hslot] at hxget; cases hxget
            rw [List.getElem?_set_ne hne]; exact hxget
    · cases hstep

end SalMemoryModel
