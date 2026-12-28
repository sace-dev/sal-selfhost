-- CoW write-value lemmas: logical-value preservation, heap well-formedness, and eager refinement.

import MemoryModel.UniformStore

namespace SalUniformSemantics

theorem cowWriteVal_evalLogical {s : CowStore} {x : BindingId} {h : HeapId} {newVal : LogicalVal}
    (hwf : CowWF s) (hx : s.handle x = some h) :
    ∀ b, evalLogical (cowWriteVal s x h newVal) b =
      if b == x then some newVal else evalLogical s b := by
  intro b
  unfold cowWriteVal
  split
  · rename_i huniq
    by_cases hbx : b = x
    · subst hbx; simp [evalLogical, hx]
    · have hb : (b == x) = false := beq_false_of_ne hbx
      simp only [evalLogical, hb, Bool.false_eq_true, ↓reduceIte]
      cases hbh : s.handle b with
      | none => rfl
      | some hbId =>
        have hne : hbId ≠ h := by
          intro heq; subst heq; exact hbx (hwf.uniqueSound hbId huniq b x hbh hx)
        simp [beq_false_of_ne hne]
  · by_cases hbx : b = x
    · subst hbx; simp [evalLogical]
    · have hb : (b == x) = false := beq_false_of_ne hbx
      simp only [evalLogical, hb, Bool.false_eq_true, ↓reduceIte]
      cases hbh : s.handle b with
      | none => rfl
      | some hbId =>
        simp [beq_false_of_ne (Nat.ne_of_lt (hwf.handlesValid b hbId hbh).1)]

theorem cowWriteVal_preserves_wf {s : CowStore} {x : BindingId} {h : HeapId} {newVal : LogicalVal}
    (hwf : CowWF s) (hx : s.handle x = some h) :
    CowWF (cowWriteVal s x h newVal) := by
  unfold cowWriteVal
  split
  · refine ⟨hwf.metaIffHandle, ?_, ?_, hwf.uniqueSound⟩
    · intro hid hge
      have hne : hid ≠ h := Nat.ne_of_gt (Nat.lt_of_lt_of_le (hwf.handlesValid x h hx).1 hge)
      simp [beq_false_of_ne hne, hwf.nextFresh hid hge]
    · intro b hid hbh
      have ⟨hlt, hsome⟩ := hwf.handlesValid b hid hbh
      refine ⟨hlt, ?_⟩
      by_cases heq : hid = h
      · subst heq; simp
      · simp [beq_false_of_ne heq, hsome]
  · refine ⟨?_, ?_, ?_, ?_⟩
    · intro b
      by_cases hbx : b = x
      · subst hbx; simp [(hwf.metaIffHandle b).mpr (by simp [hx])]
      · simp [beq_false_of_ne hbx, hwf.metaIffHandle b]
    · intro hid hge
      have hne : hid ≠ s.nextHeapId := Nat.ne_of_gt (Nat.lt_of_lt_of_le (Nat.lt_succ_self _) hge)
      simp [beq_false_of_ne hne, hwf.nextFresh hid (Nat.le_of_succ_le hge)]
    · intro b hid hbh
      by_cases hbx : b = x
      · subst hbx; simp at hbh; subst hbh; exact ⟨Nat.lt_succ_self _, by simp⟩
      · simp [beq_false_of_ne hbx] at hbh
        have ⟨hlt, hsome⟩ := hwf.handlesValid b hid hbh
        exact ⟨Nat.lt_succ_of_lt hlt, by simp [beq_false_of_ne (Nat.ne_of_lt hlt), hsome]⟩
    · intro hid huniq b1 b2 hb1 hb2
      by_cases hnew : hid = s.nextHeapId
      · subst hnew
        have h1 : b1 = x := by
          by_cases h1eq : b1 = x; · exact h1eq
          · simp [beq_false_of_ne h1eq] at hb1
            exact absurd (hwf.handlesValid b1 _ hb1).1 (Nat.lt_irrefl _)
        have h2 : b2 = x := by
          by_cases h2eq : b2 = x; · exact h2eq
          · simp [beq_false_of_ne h2eq] at hb2
            exact absurd (hwf.handlesValid b2 _ hb2).1 (Nat.lt_irrefl _)
        exact h1.trans h2.symm
      · simp [beq_false_of_ne hnew] at huniq
        have h1ne : b1 ≠ x := by intro heq; subst heq; simp at hb1; exact hnew hb1.symm
        have h2ne : b2 ≠ x := by intro heq; subst heq; simp at hb2; exact hnew hb2.symm
        simp [beq_false_of_ne h1ne] at hb1
        simp [beq_false_of_ne h2ne] at hb2
        exact hwf.uniqueSound hid huniq b1 b2 hb1 hb2

theorem cowWriteVal_toEager {s : CowStore} {x : BindingId} {h : HeapId} {m : BindingMeta} {newVal : LogicalVal}
    (hwf : CowWF s) (hm : s.meta_ x = some m) (hx : s.handle x = some h) :
    toEager (cowWriteVal s x h newVal) =
      fun b => if b == x then some (m, newVal) else toEager s b := by
  funext b
  have hmeta : (cowWriteVal s x h newVal).meta_ b = s.meta_ b := by unfold cowWriteVal; split <;> rfl
  simp only [toEager, hmeta, cowWriteVal_evalLogical hwf hx]
  by_cases hbx : b = x
  · subst hbx; simp [hm]
  · simp [beq_false_of_ne hbx]

end SalUniformSemantics
