-- Theorem 4 (part 2): Erasure of runtime read, write, take, and free operations.
import MemoryModel.Erasure

namespace SalMemoryModel

theorem erasure_runtime_ops {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} :
    (∀ id idx v, step isPod h (.read id idx) = some (h', .value v) →
      eraseHeap h' = eraseHeap h ∧
      ∃ a, findAlloc h.allocs id = some a ∧ (a.slots.map eraseSlot)[idx]? = some (some v)) ∧
    (∀ id idx v, step isPod h (.write id idx v) = some (h', .unit) →
      ∃ a, findAlloc h.allocs id = some a ∧
        eraseHeap h' = erasedReplace (eraseHeap h) id ((a.slots.map eraseSlot).set idx (some v))) ∧
    (∀ id idx v, step isPod h (.take id idx) = some (h', .value v) →
      ∃ a, findAlloc h.allocs id = some a ∧
        eraseHeap h' = erasedReplace (eraseHeap h) id ((a.slots.map eraseSlot).set idx none)) ∧
    (∀ id, step isPod h (.free id) = some (h', .unit) → eraseHeap h' = erasedRemove (eraseHeap h) id) := by
  refine ⟨?_, ?_, ?_, ?_⟩
  · intro id idx v hstep; simp only [step] at hstep; split at hstep; cases hstep
    cases hfind : findAlloc h.allocs id with
    | none => simp only [hfind] at hstep; cases hstep
    | some a =>
      simp only [hfind] at hstep; split at hstep
      · cases hslot : a.slots[idx]? with
        | none => simp only [hslot] at hstep; cases hstep
        | some st => simp only [hslot] at hstep; cases st with
          | empty => cases hstep | lent _ => cases hstep
          | filled v' => cases hstep; exact ⟨rfl, a, rfl, by simp [hslot, eraseSlot]⟩
      · cases hstep
  · intro id idx v hstep; simp only [step] at hstep; split at hstep; cases hstep
    cases hfind : findAlloc h.allocs id with
    | none => simp only [hfind] at hstep; cases hstep
    | some a =>
      simp only [hfind] at hstep; split at hstep
      · cases hslot : a.slots[idx]? with
        | none => simp only [hslot] at hstep; cases hstep
        | some st => simp only [hslot] at hstep; cases st with
          | filled _ => cases hstep | lent _ => cases hstep
          | empty =>
            cases hstep; refine ⟨a, rfl, ?_⟩
            simp only [eraseHeap]; rw [erase_replaceAlloc h.allocs id { a with slots := a.slots.set idx (.filled v) } (findAlloc_mem hfind).2]; simp [List.map_set, eraseSlot]
      · cases hstep
  · intro id idx v hstep; simp only [step] at hstep; split at hstep; cases hstep
    cases hfind : findAlloc h.allocs id with
    | none => simp only [hfind] at hstep; cases hstep
    | some a =>
      simp only [hfind] at hstep; split at hstep
      · cases hslot : a.slots[idx]? with
        | none => simp only [hslot] at hstep; cases hstep
        | some st => simp only [hslot] at hstep; cases st with
          | empty => cases hstep | lent _ => cases hstep
          | filled v' =>
            cases hstep; refine ⟨a, rfl, ?_⟩
            simp only [eraseHeap]; rw [erase_replaceAlloc h.allocs id { a with slots := a.slots.set idx .empty } (findAlloc_mem hfind).2]; simp [List.map_set, eraseSlot]
      · cases hstep
  · intro id hstep; simp only [step] at hstep; repeat (split at hstep <;> try cases hstep)
    simp only [eraseHeap, removeAlloc, erasedRemove]
    induction h.allocs with
    | nil => rfl
    | cons x rest ih => simp only [List.filter_cons, List.map_cons, eraseAlloc]; by_cases hx : x.info.allocationId != id <;> simp [hx, ih, eraseAlloc]

end SalMemoryModel
