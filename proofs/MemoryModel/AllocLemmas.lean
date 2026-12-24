-- Allocation list lookup and replacement lemmas.
import MemoryModel.Lemmas

namespace SalMemoryModel

theorem findAlloc_mem {Val : Type} {allocs : List (Allocation Val)} {id : Nat}
    {a : Allocation Val} (h : findAlloc allocs id = some a) : a ∈ allocs ∧ a.info.allocationId = id := by
  simp only [findAlloc] at h
  exact ⟨List.mem_of_find?_eq_some h, beq_iff_eq.mp (List.find?_some (p := fun (x : Allocation Val) => x.info.allocationId == id) h)⟩

theorem replaceAlloc_ids {Val : Type} (allocs : List (Allocation Val)) (id : Nat)
    (upd : Allocation Val) (hid : upd.info.allocationId = id) :
    (replaceAlloc allocs id upd).map (·.info.allocationId) = allocs.map (·.info.allocationId) := by
  rw [replaceAlloc, List.map_map]; apply List.map_congr_left; intro a _
  by_cases h : a.info.allocationId = id <;> simp [h, hid]

theorem mem_replaceAlloc {Val : Type} {allocs : List (Allocation Val)} {id : Nat}
    {upd a : Allocation Val} (hm : a ∈ replaceAlloc allocs id upd) :
    (a ∈ allocs ∧ a.info.allocationId ≠ id) ∨ a = upd := by
  rcases List.mem_map.mp hm with ⟨b, hb, hEq⟩
  by_cases h : b.info.allocationId = id
  · right; simp [h] at hEq; exact hEq.symm
  · left; simp [h] at hEq; subst hEq; exact ⟨hb, h⟩

theorem unique_alloc {Val : Type} {allocs : List (Allocation Val)}
    (hn : (allocs.map (·.info.allocationId)).Nodup) {a b : Allocation Val}
    (ha : a ∈ allocs) (hb : b ∈ allocs) (heq : a.info.allocationId = b.info.allocationId) : a = b := by
  induction allocs with
  | nil => cases ha
  | cons x rest ih =>
    simp only [List.map_cons, List.nodup_cons] at hn
    rcases List.mem_cons.mp ha with rfl | ha' <;> rcases List.mem_cons.mp hb with rfl | hb'
    · rfl
    · exact absurd (List.mem_map.mpr ⟨b, hb', heq.symm⟩) hn.1
    · exact absurd (List.mem_map.mpr ⟨a, ha', heq⟩) hn.1
    · exact ih hn.2 ha' hb'

theorem replaceAlloc_mem_other {Val : Type} {allocs : List (Allocation Val)} {id : Nat}
    {upd a : Allocation Val} (ha : a ∈ allocs) (hne : a.info.allocationId ≠ id) :
    a ∈ replaceAlloc allocs id upd :=
  List.mem_map.mpr ⟨a, ha, by simp [hne]⟩

theorem replaceAlloc_mem_upd {Val : Type} {allocs : List (Allocation Val)} {id : Nat}
    {upd a : Allocation Val} (ha : a ∈ allocs) (heq : a.info.allocationId = id) :
    upd ∈ replaceAlloc allocs id upd :=
  List.mem_map.mpr ⟨a, ha, by simp [heq]⟩

end SalMemoryModel
