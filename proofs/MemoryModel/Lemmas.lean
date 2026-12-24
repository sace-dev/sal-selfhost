-- Structural lemmas for ranges, slot updates, and allocation replacement.
import MemoryModel.Step

namespace SalMemoryModel

theorem length_clearRange {Val : Type} (slots : List (SlotState Val)) (s c : Nat) :
    (clearRange slots s c).length = slots.length := by
  induction c generalizing slots s with | zero => rfl | succ n ih => simp [clearRange, ih, List.length_set]

theorem length_writeRange {Val : Type} (slots : List (SlotState Val)) (s : Nat) (vs : List Val) :
    (writeRange slots s vs).length = slots.length := by
  induction vs generalizing slots s with | nil => rfl | cons v r ih => simp [writeRange, ih, List.length_set]

theorem mem_set_or {α : Type} {xs : List α} {idx : Nat} {v x : α}
    (hx : x ∈ xs.set idx v) : x ∈ xs ∨ x = v := by
  rcases List.mem_iff_getElem.mp hx with ⟨i, hi, rfl⟩
  rw [List.length_set] at hi
  by_cases h : idx = i
  · subst h; right; simp [List.getElem_set_self]
  · left; rw [List.getElem_set_ne h]; exact List.getElem_mem hi

theorem lent_mem_clearRange {Val : Type} {slots : List (SlotState Val)} {s c sid : Nat}
    (hm : SlotState.lent sid ∈ clearRange slots s c) : SlotState.lent sid ∈ slots := by
  induction c generalizing slots s with
  | zero => exact hm | succ n ih => rcases mem_set_or (ih hm) with h | h; exact h; cases h

theorem lent_mem_writeRange {Val : Type} {slots : List (SlotState Val)} {s sid : Nat}
    {vs : List Val} (hm : SlotState.lent sid ∈ writeRange slots s vs) : SlotState.lent sid ∈ slots := by
  induction vs generalizing slots s with
  | nil => exact hm | cons v r ih => rcases mem_set_or (ih hm) with h | h; exact h; cases h

theorem readFilledRange_ne_lent {Val : Type} {slots : List (SlotState Val)}
    {s c idx sid : Nat} {vs : List Val}
    (hr : readFilledRange slots s c = some vs) (hg : slots[idx]? = some (.lent sid)) :
    idx < s ∨ s + c ≤ idx := by
  induction c generalizing s vs with
  | zero => omega
  | succ n ih =>
    simp only [readFilledRange] at hr
    cases hs : slots[s]? with
    | none => rw [hs] at hr; cases hr
    | some st =>
      rw [hs] at hr; cases st with
      | empty => cases hr | lent _ => cases hr
      | filled v =>
        cases hr2 : readFilledRange slots (s + 1) n with
        | none => rw [hr2] at hr; cases hr
        | some rest =>
          have hne : idx ≠ s := by intro h; subst h; rw [hs] at hg; cases hg
          have := ih hr2; omega

theorem readFilledRange_len {Val : Type} {slots : List (SlotState Val)}
    {s c : Nat} {vs : List Val} (hr : readFilledRange slots s c = some vs) : vs.length = c := by
  induction c generalizing s vs with
  | zero => simp [readFilledRange] at hr; subst hr; rfl
  | succ n ih =>
    simp only [readFilledRange] at hr
    cases hs : slots[s]? with
    | none => rw [hs] at hr; cases hr
    | some st =>
      rw [hs] at hr; cases st with
      | empty => cases hr | lent _ => cases hr
      | filled v =>
        cases hr2 : readFilledRange slots (s + 1) n with
        | none => rw [hr2] at hr; cases hr
        | some rest => rw [hr2] at hr; cases hr; simp [ih hr2]

theorem clearRange_get_out {Val : Type} {slots : List (SlotState Val)} {s c idx : Nat}
    (hout : idx < s ∨ s + c ≤ idx) : (clearRange slots s c)[idx]? = slots[idx]? := by
  induction c generalizing slots s with
  | zero => rfl | succ n ih => simp only [clearRange]; rw [ih (by omega), List.getElem?_set_ne (by omega)]

theorem rangeAllEmpty_ne_lent {Val : Type} {slots : List (SlotState Val)}
    {s c idx sid : Nat} (he : rangeAllEmpty slots s c = true) (hg : slots[idx]? = some (.lent sid)) :
    idx < s ∨ s + c ≤ idx := by
  induction c generalizing s with
  | zero => omega
  | succ n ih =>
    simp only [rangeAllEmpty] at he
    cases hs : slots[s]? with
    | none => rw [hs] at he; cases he
    | some st =>
      rw [hs] at he; cases st with
      | filled _ => cases he | lent _ => cases he
      | empty =>
        have hne : idx ≠ s := by intro h; subst h; rw [hs] at hg; cases hg
        have := ih he; omega

theorem writeRange_get_out {Val : Type} {slots : List (SlotState Val)} {s idx : Nat}
    {vs : List Val} (hout : idx < s ∨ s + vs.length ≤ idx) :
    (writeRange slots s vs)[idx]? = slots[idx]? := by
  induction vs generalizing slots s with
  | nil => rfl
  | cons v r ih => simp only [writeRange, List.length_cons] at *; rw [ih (by omega), List.getElem?_set_ne (by omega)]

end SalMemoryModel
