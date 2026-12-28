-- Disjoint field-path write commutativity at arbitrary projection depth.

import MemoryModel.UniformTypes

namespace SalUniformSemantics

theorem updatePath_disjoint_commute
    (v v1 v2 : LogicalVal) (p1 p2 : PlacePath)
    (hdisj : pathsOverlap p1 p2 = false) :
    updatePath (updatePath v p1 v1) p2 v2 = updatePath (updatePath v p2 v2) p1 v1 := by
  induction p1 generalizing v p2 with
  | nil => simp [pathsOverlap, isPrefix] at hdisj
  | cons f1 fs1 ih =>
    cases p2 with
    | nil => simp [pathsOverlap, isPrefix] at hdisj
    | cons f2 fs2 =>
      by_cases hfeq : f1 = f2
      · subst hfeq
        have hsub : pathsOverlap fs1 fs2 = false := by simpa [pathsOverlap, isPrefix] using hdisj
        cases v with
        | atom a =>
          simp only [updatePath]; congr 1; funext k
          by_cases hk : k = f1
          · subst hk; simp [ih (.atom 0) fs2 hsub]
          · simp [beq_false_of_ne hk]
        | node m =>
          simp only [updatePath]; congr 1; funext k
          by_cases hk : k = f1
          · subst hk; simp [ih (m k) fs2 hsub]
          · simp [beq_false_of_ne hk]
      · have hne12 : (f1 == f2) = false := beq_false_of_ne hfeq
        have hne21 : (f2 == f1) = false := beq_false_of_ne (Ne.symm hfeq)
        cases v with
        | atom a =>
          simp only [updatePath]; congr 1; funext k
          by_cases hk2 : k = f2
          · subst hk2; simp [hne21]
          · by_cases hk1 : k = f1
            · subst hk1; simp [hne12]
            · simp [beq_false_of_ne hk2, beq_false_of_ne hk1]
        | node m =>
          simp only [updatePath]; congr 1; funext k
          by_cases hk2 : k = f2
          · subst hk2; simp [hne21]
          · by_cases hk1 : k = f1
            · subst hk1; simp [hne12]
            · simp [beq_false_of_ne hk2, beq_false_of_ne hk1]

end SalUniformSemantics
