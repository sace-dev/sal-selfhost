import SAL.Simd.Lanes

/-!
# Bit-Exact SIMD Lane Shuffle, Horizontal Tree-Reduce, Dot Product & Movemask

Pure-kernel Lean 4 proofs establishing equivalence between vectorized SIMD
shuffles, pairwise horizontal reductions, dot products, and sign-bit masks
versus their sequential scalar specifications.
-/

namespace SAL.Simd

def shuffle4u32 (v : BitVec 128) (idx : Fin 4 → Fin 4) : BitVec 128 :=
  pack4u32 (lane4u32 v (idx ⟨0, by omega⟩))
           (lane4u32 v (idx ⟨1, by omega⟩))
           (lane4u32 v (idx ⟨2, by omega⟩))
           (lane4u32 v (idx ⟨3, by omega⟩))

theorem shuffle4u32_lane (v : BitVec 128) (idx : Fin 4 → Fin 4) (i : Fin 4) :
    lane4u32 (shuffle4u32 v idx) i = lane4u32 v (idx i) := by
  rcases i with ⟨i, hi⟩
  have h := lane4u32_pack4u32 (lane4u32 v (idx ⟨0, by omega⟩))
                              (lane4u32 v (idx ⟨1, by omega⟩))
                              (lane4u32 v (idx ⟨2, by omega⟩))
                              (lane4u32 v (idx ⟨3, by omega⟩))
  match i, hi with
  | 0, _ => exact h.1
  | 1, _ => exact h.2.1
  | 2, _ => exact h.2.2.1
  | 3, _ => exact h.2.2.2

theorem shuffle4u32_id (v : BitVec 128) : shuffle4u32 v id = v := by
  exact pack4u32_eta v

def simdHsum4u32 (v : BitVec 128) : BitVec 32 :=
  (lane4u32 v ⟨0, by omega⟩ + lane4u32 v ⟨2, by omega⟩) +
  (lane4u32 v ⟨1, by omega⟩ + lane4u32 v ⟨3, by omega⟩)

def scalarHsum4u32 (v : BitVec 128) : BitVec 32 :=
  (((0#32 + lane4u32 v ⟨0, by omega⟩) + lane4u32 v ⟨1, by omega⟩) +
    lane4u32 v ⟨2, by omega⟩) + lane4u32 v ⟨3, by omega⟩

theorem simdHsum4u32_eq_scalar (v : BitVec 128) :
    simdHsum4u32 v = scalarHsum4u32 v := by
  unfold simdHsum4u32 scalarHsum4u32
  apply BitVec.eq_of_toNat_eq
  simp only [BitVec.toNat_add, BitVec.toNat_ofNat]
  omega

def simdDot4u32 (a b : BitVec 128) : BitVec 32 :=
  simdHsum4u32 (pack4u32
    (lane4u32 a ⟨0, by omega⟩ * lane4u32 b ⟨0, by omega⟩)
    (lane4u32 a ⟨1, by omega⟩ * lane4u32 b ⟨1, by omega⟩)
    (lane4u32 a ⟨2, by omega⟩ * lane4u32 b ⟨2, by omega⟩)
    (lane4u32 a ⟨3, by omega⟩ * lane4u32 b ⟨3, by omega⟩))

def scalarDot4u32 (a b : BitVec 128) : BitVec 32 :=
  lane4u32 a ⟨0, by omega⟩ * lane4u32 b ⟨0, by omega⟩ +
  lane4u32 a ⟨1, by omega⟩ * lane4u32 b ⟨1, by omega⟩ +
  lane4u32 a ⟨2, by omega⟩ * lane4u32 b ⟨2, by omega⟩ +
  lane4u32 a ⟨3, by omega⟩ * lane4u32 b ⟨3, by omega⟩

theorem simdDot4u32_eq_scalar (a b : BitVec 128) :
    simdDot4u32 a b = scalarDot4u32 a b := by
  unfold simdDot4u32 scalarDot4u32
  rw [simdHsum4u32_eq_scalar]
  unfold scalarHsum4u32
  have h := lane4u32_pack4u32
    (lane4u32 a ⟨0, by omega⟩ * lane4u32 b ⟨0, by omega⟩)
    (lane4u32 a ⟨1, by omega⟩ * lane4u32 b ⟨1, by omega⟩)
    (lane4u32 a ⟨2, by omega⟩ * lane4u32 b ⟨2, by omega⟩)
    (lane4u32 a ⟨3, by omega⟩ * lane4u32 b ⟨3, by omega⟩)
  rw [h.1, h.2.1, h.2.2.1, h.2.2.2]
  simp [BitVec.zero_add]

theorem simdDot4u32_comm (a b : BitVec 128) :
    simdDot4u32 a b = simdDot4u32 b a := by
  rw [simdDot4u32_eq_scalar, simdDot4u32_eq_scalar]
  unfold scalarDot4u32
  simp [BitVec.mul_comm]

def movemask4u32 (v : BitVec 128) : BitVec 4 :=
  let b0 := BitVec.ofBool (lane4u32 v ⟨0, by omega⟩).msb
  let b1 := BitVec.ofBool (lane4u32 v ⟨1, by omega⟩).msb
  let b2 := BitVec.ofBool (lane4u32 v ⟨2, by omega⟩).msb
  let b3 := BitVec.ofBool (lane4u32 v ⟨3, by omega⟩).msb
  (((b3 ++ b2) ++ (b1 ++ b0))).cast (by decide)

theorem movemask4u32_bit (v : BitVec 128) (i : Fin 4) :
    (movemask4u32 v)[i.val] = (lane4u32 v i).msb := by
  rcases i with ⟨i, hi⟩
  unfold movemask4u32
  match i, hi with
  | 0, _ | 1, _ | 2, _ | 3, _ =>
    generalize (lane4u32 v ⟨0, by omega⟩).msb = m0
    generalize (lane4u32 v ⟨1, by omega⟩).msb = m1
    generalize (lane4u32 v ⟨2, by omega⟩).msb = m2
    generalize (lane4u32 v ⟨3, by omega⟩).msb = m3
    cases m0 <;> cases m1 <;> cases m2 <;> cases m3 <;> (dsimp only; decide +revert)

end SAL.Simd
