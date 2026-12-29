/-!
# Bit-Exact SIMD Saturating Arithmetic & Byte-Swap Proofs

Pure-kernel Lean 4 proofs for unsigned 32-bit saturating add/sub and 32-bit endianness swap.
-/

namespace SAL.Simd

def uaddSat32 (a b : BitVec 32) : BitVec 32 :=
  let s := a + b
  if s < a then BitVec.allOnes 32 else s

theorem uaddSat32_no_overflow (a b : BitVec 32) (h : a.toNat + b.toNat < 2 ^ 32) :
    uaddSat32 a b = a + b := by
  unfold uaddSat32
  have hlt : ¬ (a + b < a) := by
    simp only [BitVec.lt_def, BitVec.toNat_add, Nat.mod_eq_of_lt h]
    omega
  simp [hlt]

theorem uaddSat32_overflow (a b : BitVec 32) (h : 2 ^ 32 ≤ a.toNat + b.toNat) :
    uaddSat32 a b = BitVec.allOnes 32 := by
  unfold uaddSat32
  have ha := a.isLt
  have hb := b.isLt
  have hlt : a + b < a := by
    simp only [BitVec.lt_def, BitVec.toNat_add]
    have hmod : (a.toNat + b.toNat) % 2 ^ 32 = a.toNat + b.toNat - 2 ^ 32 := by omega
    omega
  simp [hlt]

theorem uaddSat32_comm (a b : BitVec 32) : uaddSat32 a b = uaddSat32 b a := by
  by_cases h : a.toNat + b.toNat < 2 ^ 32
  · have h' : b.toNat + a.toNat < 2 ^ 32 := by omega
    rw [uaddSat32_no_overflow a b h, uaddSat32_no_overflow b a h', BitVec.add_comm]
  · have h1 : 2 ^ 32 ≤ a.toNat + b.toNat := by omega
    have h2 : 2 ^ 32 ≤ b.toNat + a.toNat := by omega
    rw [uaddSat32_overflow a b h1, uaddSat32_overflow b a h2]

theorem uaddSat32_zero_right (a : BitVec 32) : uaddSat32 a 0#32 = a := by
  have h : a.toNat + (0#32).toNat < 2 ^ 32 := by simp; exact a.isLt
  rw [uaddSat32_no_overflow a 0#32 h, BitVec.add_zero]

def usubSat32 (a b : BitVec 32) : BitVec 32 :=
  if a < b then 0#32 else a - b

theorem usubSat32_no_underflow (a b : BitVec 32) (h : b.toNat ≤ a.toNat) :
    usubSat32 a b = a - b := by
  unfold usubSat32
  have hlt : ¬ (a < b) := by simp [BitVec.lt_def]; omega
  simp [hlt]

theorem usubSat32_underflow (a b : BitVec 32) (h : a.toNat < b.toNat) :
    usubSat32 a b = 0#32 := by
  unfold usubSat32
  have hlt : a < b := by simp [BitVec.lt_def]; omega
  simp [hlt]

theorem usubSat32_self (a : BitVec 32) : usubSat32 a a = 0#32 := by
  rw [usubSat32_no_underflow a a (Nat.le_refl _), BitVec.sub_self]

def bswap32 (x : BitVec 32) : BitVec 32 :=
  let b0 := x.extractLsb' 0 8
  let b1 := x.extractLsb' 8 8
  let b2 := x.extractLsb' 16 8
  let b3 := x.extractLsb' 24 8
  (((b0 ++ b1) ++ (b2 ++ b3))).cast (by decide)

theorem bswap32_byte0_eq_byte3 (x : BitVec 32) :
    (bswap32 x).extractLsb' 0 8 = x.extractLsb' 24 8 := by
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, bswap32, BitVec.getLsbD_extractLsb',
             BitVec.getLsbD_cast, BitVec.getLsbD_append, hk, decide_true, Bool.true_and]
  have h16 : k < 16 := by omega
  simp [h16, hk]

theorem bswap32_byte3_eq_byte0 (x : BitVec 32) :
    (bswap32 x).extractLsb' 24 8 = x.extractLsb' 0 8 := by
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, bswap32, BitVec.getLsbD_extractLsb',
             BitVec.getLsbD_cast, BitVec.getLsbD_append, hk, decide_true, Bool.true_and]
  have h16 : ¬ (24 + k < 16) := by omega
  have h8 : ¬ (24 + k - 16 < 8) := by omega
  simp [h16, h8, show 24 + k - 16 - 8 < 8 by omega]
  congr 1; omega

theorem bswap32_involutive (x : BitVec 32) : bswap32 (bswap32 x) = x := by
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, bswap32, BitVec.getLsbD_cast,
             BitVec.getLsbD_append, BitVec.getLsbD_extractLsb']
  by_cases h1 : k < 8
  · simp [h1, show k < 16 by omega, show ¬ (24 + k < 16) by omega,
          show ¬ (24 + k - 16 < 8) by omega, show 24 + k - 16 - 8 < 8 by omega]
    congr 1; omega
  · by_cases h2 : k < 16
    · simp [h1, h2, show k - 8 < 8 by omega, show ¬ (16 + (k - 8) < 16) by omega]
      congr 1; omega
    · by_cases h3 : k < 24
      · simp [h2, show k - 16 < 8 by omega, show 8 + (k - 16) < 16 by omega,
              show ¬ (8 + (k - 16) < 8) by omega]
        congr 1; omega
      · simp [h2, show ¬ (k - 16 < 8) by omega, show k - 16 - 8 < 8 by omega,
              show k - 16 - 8 < 16 by omega]
        congr 1; omega

end SAL.Simd
