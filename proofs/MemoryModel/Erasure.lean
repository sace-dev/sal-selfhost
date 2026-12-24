-- Theorem 4: Erasure (removing ghost state produces identical runtime values).
import MemoryModel.SafetyLinearity

namespace SalMemoryModel

abbrev ErasedHeap (Val : Type) := List (Nat × List (Option Val))

def eraseSlot {Val : Type} : SlotState Val → Option Val
  | .empty => none | .filled v => some v | .lent _ => none

def eraseAlloc {Val : Type} (a : Allocation Val) : Nat × List (Option Val) :=
  (a.info.allocationId, a.slots.map eraseSlot)

def eraseHeap {Val : Type} (h : HeapState Val) : ErasedHeap Val :=
  h.allocs.map eraseAlloc

def erasedReplace {Val : Type} (eh : ErasedHeap Val) (id : Nat)
    (slots : List (Option Val)) : ErasedHeap Val :=
  eh.map (fun e => if e.1 == id then (id, slots) else e)

def erasedRemove {Val : Type} (eh : ErasedHeap Val) (id : Nat) : ErasedHeap Val :=
  eh.filter (fun e => e.1 != id)

theorem erase_replaceAlloc {Val : Type} (allocs : List (Allocation Val)) (id : Nat)
    (upd : Allocation Val) (hid : upd.info.allocationId = id) :
    (replaceAlloc allocs id upd).map eraseAlloc =
      erasedReplace (allocs.map eraseAlloc) id (upd.slots.map eraseSlot) := by
  rw [replaceAlloc, erasedReplace, List.map_map, List.map_map]
  apply List.map_congr_left; intro a _
  by_cases h : a.info.allocationId = id <;> simp [h, eraseAlloc, hid]

private theorem erasedReplace_same {Val : Type} {allocs : List (Allocation Val)} {id : Nat}
    {a : Allocation Val} (hn : (allocs.map (·.info.allocationId)).Nodup)
    (hfind : findAlloc allocs id = some a) :
    erasedReplace (allocs.map eraseAlloc) id (a.slots.map eraseSlot) = allocs.map eraseAlloc := by
  rcases findAlloc_mem hfind with ⟨hamem, haid⟩
  rw [erasedReplace, List.map_map]
  apply List.map_congr_left; intro x hx
  simp only [Function.comp_apply, eraseAlloc]
  by_cases h : x.info.allocationId = id
  · have hxa := unique_alloc hn hx hamem (h.trans haid.symm); subst hxa; simp [h]
  · simp [h]

private theorem map_eraseSlot_set_same {Val : Type} {slots : List (SlotState Val)} {idx : Nat}
    {s1 s2 : SlotState Val} (hg : slots[idx]? = some s1) (he : eraseSlot s1 = eraseSlot s2) :
    (slots.set idx s2).map eraseSlot = slots.map eraseSlot := by
  rw [List.map_set]
  apply List.ext_getElem
  · simp
  · intro i hi1 hi2
    by_cases hEq : idx = i
    · subst hEq
      have hlt : idx < slots.length := by simpa using hi2
      have hq : slots[idx]? = some slots[idx] := List.getElem?_eq_getElem hlt
      rw [hg] at hq; cases hq; simp [List.getElem_set_self, he]
    · simp [List.getElem_set_ne hEq]

theorem erasure_ghost_ops_noop {Val : Type} {isPod : Val → Bool} {h h' : HeapState Val} {res : StepResult Val}
    (hwf : HeapWF h) :
    (∀ id idx, step isPod h (.slotLend id idx) = some (h', res) → eraseHeap h' = eraseHeap h) ∧
    (∀ slot id, step isPod h (.slotReturn slot id) = some (h', res) → eraseHeap h' = eraseHeap h) ∧
    (∀ id, step isPod h (.forget id) = some (h', res) → eraseHeap h' = eraseHeap h) := by
  refine ⟨?_, ?_, ?_⟩
  · intro id idx hstep; simp only [step] at hstep; split at hstep; cases hstep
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
            cases hstep; simp only [eraseHeap]
            rw [erase_replaceAlloc h.allocs id { a with slots := a.slots.set idx (.lent h.nextSlotId) } (findAlloc_mem hfind).2]
            rw [map_eraseSlot_set_same (s2 := .lent h.nextSlotId) hslot rfl]
            exact erasedReplace_same hwf.allocIdsUnique hfind
      · cases hstep
  · intro slot id hstep; simp only [step] at hstep; split at hstep; cases hstep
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
            · simp only [hsidEq] at hstep; cases hstep; simp only [eraseHeap]
              rw [erase_replaceAlloc h.allocs id { a with slots := a.slots.set slot.index .empty } (findAlloc_mem hfind).2]
              rw [map_eraseSlot_set_same (s2 := .empty) hslot rfl]
              exact erasedReplace_same hwf.allocIdsUnique hfind
            · simp only [hsidEq] at hstep; cases hstep
      · cases hstep
  · intro id hstep; simp only [step] at hstep; split at hstep; cases hstep; cases hstep; rfl

end SalMemoryModel
