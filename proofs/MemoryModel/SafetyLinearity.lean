-- Theorems 2 (Memory Safety), 3 (Linearity), and 5 (Full-Array Conversion).
import MemoryModel.SoundnessFree

namespace SalMemoryModel

-- THEOREM 2: MEMORY SAFETY
theorem safety_no_oob_read {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id idx : Nat} {a : Allocation Val}
    (hfind : findAlloc h.allocs id = some a) (hoob : a.info.capacity ≤ idx) :
    step isPod h (.read id idx) = none := by
  simp only [step]; split; rfl; rw [hfind]; simp [Nat.not_lt.mpr hoob]

theorem safety_no_oob_write {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id idx : Nat} {v : Val}
    {a : Allocation Val} (hfind : findAlloc h.allocs id = some a) (hoob : a.info.capacity ≤ idx) :
    step isPod h (.write id idx v) = none := by
  simp only [step]; split; rfl; rw [hfind]; simp [Nat.not_lt.mpr hoob]

theorem safety_no_uninit_read {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id idx : Nat} {a : Allocation Val}
    (hfind : findAlloc h.allocs id = some a) (hempty : a.slots[idx]? = some .empty) :
    step isPod h (.read id idx) = none := by
  simp only [step]; split; rfl; simp only [hfind]; split; simp [hempty]; rfl

theorem safety_no_double_free {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {id : Nat} {res : StepResult Val}
    (hfree : step isPod h (.free id) = some (h', res)) : step isPod h' (.free id) = none := by
  simp only [step] at hfree
  repeat (split at hfree <;> try cases hfree)
  simp [step, removeMem]

theorem safety_no_foreign_free {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id : Nat} {a : Allocation Val}
    (hfind : findAlloc h.allocs id = some a) (hfor : a.info.origin = .foreign) :
    step isPod h (.free id) = none := by
  simp only [step]; split; rfl; rw [hfind]; simp [hfor]

theorem safety_no_free_while_lent {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id : Nat} {a : Allocation Val}
    {sid : Nat} (hfind : findAlloc h.allocs id = some a) (hlent : SlotState.lent sid ∈ a.slots) :
    step isPod h (.free id) = none := by
  have hany : hasLentSlot a.slots = true := List.any_eq_true.mpr ⟨.lent sid, hlent, rfl⟩
  simp only [step]; split; rfl; rw [hfind]; simp [hany]

theorem safety_no_cross_alloc_slot_return {Val : Type} {isPod : Val → Bool} {h : HeapState Val}
    {slot : EmptySlotHandle} {id : Nat} (hne : slot.allocationId ≠ id) :
    step isPod h (.slotReturn slot id) = none := by
  simp [step, hne]

-- THEOREM 3: LINEARITY
theorem linearity_multi_step {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {ops : List (Op Val)}
    (hwf : HeapWF h) (hrun : stepMany isPod h ops = some h') :
    h'.liveMemories.Nodup ∧ h'.liveSlots.Nodup := by
  induction ops generalizing h with
  | nil => cases hrun; exact ⟨hwf.liveMemoriesNodup, hwf.liveSlotsNodup⟩
  | cons op rest ih =>
    simp only [stepMany] at hrun
    cases hs : step isPod h op with
    | none => rw [hs] at hrun; cases hrun
    | some pair => rw [hs] at hrun; exact ih (step_preserves_wf hwf hs) hrun

-- THEOREM 5: FULL-ARRAY CONVERSION
theorem full_array_free_succeeds {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id : Nat} {a : Allocation Val}
    (hwf : HeapWF h) (hlive : { allocationId := id } ∈ h.liveMemories)
    (hfind : findAlloc h.allocs id = some a) (hheap : a.info.origin = .heap)
    (hwhole : a.info.isWhole = true) (hempty : ∀ s ∈ a.slots, s = .empty) :
    ∃ h', step isPod h (.free id) = some (h', .unit) ∧ HeapWF h' ∧ findAlloc h'.allocs id = none := by
  have hnoLent : hasLentSlot a.slots = false := by
    rw [Bool.eq_false_iff]; intro ht
    rcases List.any_eq_true.mp ht with ⟨s, hs, hm⟩; rw [hempty s hs] at hm; cases hm
  have hallDrop : allDroppable isPod a.slots = true :=
    List.all_eq_true.mpr (fun s hs => by rw [hempty s hs]; rfl)
  have hstep : step isPod h (.free id) =
      some ({ h with allocs := removeAlloc h.allocs id,
                     liveMemories := removeMem h.liveMemories id }, .unit) := by
    simp [step, hlive, hfind, hheap, hwhole, hnoLent, hallDrop]
  refine ⟨_, hstep, step_preserves_wf hwf hstep, ?_⟩
  exact List.find?_eq_none.mpr (fun x hx => by
    simp only [removeAlloc, List.mem_filter, bne_iff_ne, ne_eq] at hx; simp [hx.2])


theorem safety_no_nonpod_free {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id : Nat}
    {a : Allocation Val} {v : Val} (hfind : findAlloc h.allocs id = some a)
    (hmem : SlotState.filled v ∈ a.slots) (hnonpod : isPod v = false) :
    step isPod h (.free id) = none := by
  have hdrop : allDroppable isPod a.slots = false := by
    rw [allDroppable, Bool.eq_false_iff]; intro hall
    have h1 := List.all_eq_true.mp hall (.filled v) hmem
    simp [slotDroppable, hnonpod] at h1
  simp only [step]; split; rfl; rw [hfind]; simp [hdrop]

theorem pod_array_free_succeeds {Val : Type} {isPod : Val → Bool} {h : HeapState Val} {id : Nat}
    {a : Allocation Val} (hwf : HeapWF h) (hlive : { allocationId := id } ∈ h.liveMemories)
    (hfind : findAlloc h.allocs id = some a) (hheap : a.info.origin = .heap)
    (hwhole : a.info.isWhole = true) (hpod : ∀ s ∈ a.slots, slotDroppable isPod s = true) :
    ∃ h', step isPod h (.free id) = some (h', .unit) ∧ HeapWF h' ∧ findAlloc h'.allocs id = none := by
  have hnoLent : hasLentSlot a.slots = false := by
    rw [Bool.eq_false_iff]; intro ht
    rcases List.any_eq_true.mp ht with ⟨s, hs, hm⟩
    have hp := hpod s hs; cases s <;> simp [slotDroppable] at hp hm
  have hallDrop : allDroppable isPod a.slots = true := List.all_eq_true.mpr hpod
  have hstep : step isPod h (.free id) =
      some ({ h with allocs := removeAlloc h.allocs id,
                     liveMemories := removeMem h.liveMemories id }, .unit) := by
    simp [step, hlive, hfind, hheap, hwhole, hnoLent, hallDrop]
  refine ⟨_, hstep, step_preserves_wf hwf hstep, ?_⟩
  exact List.find?_eq_none.mpr (fun x hx => by
    simp only [removeAlloc, List.mem_filter, bne_iff_ne, ne_eq] at hx; simp [hx.2])

end SalMemoryModel
