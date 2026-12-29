/-!
# Scalar SWAR Carry-Split Identity (`BitVec (w + 1)`)

Proves for every bit width `w + 1` that adding masked low `w` bits and XORing
the masked MSB XOR yields exact wrapping addition `x + y`.
-/

namespace SAL.Simd

theorem toNat_and_lowMask {w : Nat} (x : BitVec (w + 1)) :
    (x &&& BitVec.ofNat (w + 1) (2 ^ w - 1)).toNat = x.toNat % 2 ^ w := by
  apply Nat.eq_of_testBit_eq; intro k
  rw [BitVec.toNat_and, Nat.testBit_and, BitVec.toNat_ofNat]
  have hlt : 2 ^ w - 1 < 2 ^ (w + 1) := by
    have := Nat.two_pow_pos w; rw [Nat.pow_succ]; omega
  rw [Nat.mod_eq_of_lt hlt, Nat.testBit_two_pow_sub_one, Nat.testBit_mod_two_pow]
  cases h : decide (k < w) <;> simp

private theorem nat_testBit_mod_pow2 (n w k : Nat) (hk : k < w) :
    (n % 2 ^ w).testBit k = n.testBit k := by
  rw [Nat.testBit_mod_two_pow]; simp [hk]

private theorem mod_mul_two_div (n p : Nat) (hp : 0 < p) :
    n % (p * 2) / p = n / p % 2 := by
  have h1 := Nat.div_add_mod n p
  have h2 := Nat.div_add_mod (n / p) 2
  have hr : n % p < p := Nat.mod_lt n hp
  have hq : n / p % 2 < 2 := Nat.mod_lt _ (by omega)
  have heq : n = (p * 2) * (n / p / 2) + (p * (n / p % 2) + n % p) := by
    have : p * (n / p) = (p * 2) * (n / p / 2) + p * (n / p % 2) := by
      calc p * (n / p) = p * (2 * (n / p / 2) + n / p % 2) := by rw [h2]
        _ = (p * 2) * (n / p / 2) + p * (n / p % 2) := by rw [Nat.mul_add, ← Nat.mul_assoc]
    omega
  have hrem : p * (n / p % 2) + n % p < p * 2 := by
    match h : n / p % 2, hq with
    | 0, _ => simp; omega
    | 1, _ => simp; omega
  calc n % (p * 2) / p
      = (p * 2 * (n / p / 2) + (p * (n / p % 2) + n % p)) % (p * 2) / p := by rw [← heq]
    _ = (p * (n / p % 2) + n % p) / p := by rw [Nat.mul_add_mod, Nat.mod_eq_of_lt hrem]
    _ = n / p % 2 := by rw [Nat.mul_add_div hp, Nat.div_eq_of_lt hr, Nat.add_zero]

theorem swar_scalar_eq {w : Nat} (x y : BitVec (w + 1)) :
    ((x &&& BitVec.ofNat (w + 1) (2 ^ w - 1)) + (y &&& BitVec.ofNat (w + 1) (2 ^ w - 1))) ^^^
    ((x ^^^ y) &&& BitVec.ofNat (w + 1) (2 ^ w)) = x + y := by
  have hloX := toNat_and_lowMask x
  have hloY := toNat_and_lowMask y
  have hsum : ((x &&& BitVec.ofNat (w + 1) (2 ^ w - 1)) +
               (y &&& BitVec.ofNat (w + 1) (2 ^ w - 1))).toNat =
              x.toNat % 2 ^ w + y.toNat % 2 ^ w := by
    rw [BitVec.toNat_add, hloX, hloY]
    have hx := Nat.mod_lt x.toNat (Nat.two_pow_pos w)
    have hy := Nat.mod_lt y.toNat (Nat.two_pow_pos w)
    exact Nat.mod_eq_of_lt (by rw [Nat.pow_succ]; omega)
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, BitVec.getLsbD_xor, BitVec.getLsbD_and]
  simp only [BitVec.getLsbD, BitVec.toNat_ofNat, hsum, BitVec.toNat_add]
  have hmaskMod : (2 ^ w) % 2 ^ (w + 1) = 2 ^ w :=
    Nat.mod_eq_of_lt (Nat.pow_lt_pow_right (by omega) (by omega))
  rw [hmaskMod]
  by_cases hlt : k < w
  · have hmask : (2 ^ w).testBit k = false := by
      rw [Nat.testBit_two_pow]; exact decide_eq_false (by omega)
    rw [hmask, Bool.and_false, Bool.xor_false]
    have hmod : (x.toNat + y.toNat) % 2 ^ (w + 1) % 2 ^ w =
                (x.toNat % 2 ^ w + y.toNat % 2 ^ w) % 2 ^ w := by
      rw [Nat.pow_succ, Nat.mod_mul_right_mod, Nat.add_mod]
    rw [← nat_testBit_mod_pow2 (x.toNat % 2 ^ w + y.toNat % 2 ^ w) w k hlt,
        ← nat_testBit_mod_pow2 ((x.toNat + y.toNat) % 2 ^ (w + 1)) w k hlt, hmod]
  · have hkw : k = w := by omega
    subst k
    have hmask : (2 ^ w).testBit w = true := by rw [Nat.testBit_two_pow]; simp
    rw [hmask, Bool.and_true]
    simp only [Nat.testBit_eq_decide_div_mod_eq]
    have hpos : 0 < 2 ^ w := Nat.two_pow_pos w
    have hpow : 2 ^ (w + 1) = 2 ^ w * 2 := Nat.pow_succ 2 w
    have hdx := (Nat.div_add_mod x.toNat (2 ^ w)).symm
    have hdy := (Nat.div_add_mod y.toNat (2 ^ w)).symm
    have hds := (Nat.div_add_mod (x.toNat % 2 ^ w + y.toNat % 2 ^ w) (2 ^ w)).symm
    have hsm : (x.toNat % 2 ^ w + y.toNat % 2 ^ w) % 2 ^ w < 2 ^ w := Nat.mod_lt _ hpos
    have hsumEq : x.toNat + y.toNat =
        2 ^ w * (x.toNat / 2 ^ w + y.toNat / 2 ^ w + (x.toNat % 2 ^ w + y.toNat % 2 ^ w) / 2 ^ w) +
        (x.toNat % 2 ^ w + y.toNat % 2 ^ w) % 2 ^ w := by
      rw [Nat.mul_add, Nat.mul_add, Nat.add_assoc, ← hds]; omega
    have hdiv : (x.toNat + y.toNat) / 2 ^ w =
        x.toNat / 2 ^ w + y.toNat / 2 ^ w + (x.toNat % 2 ^ w + y.toNat % 2 ^ w) / 2 ^ w := by
      rw [hsumEq, Nat.mul_add_div hpos, Nat.div_eq_of_lt hsm, Nat.add_zero]
    rw [hpow, mod_mul_two_div _ _ hpos, hdiv]
    have hxm := Nat.mod_lt x.toNat hpos; have hym := Nat.mod_lt y.toNat hpos
    have hxq : x.toNat / 2 ^ w < 2 := by rw [Nat.div_lt_iff_lt_mul hpos]; have := x.isLt; omega
    have hyq : y.toNat / 2 ^ w < 2 := by rw [Nat.div_lt_iff_lt_mul hpos]; have := y.isLt; omega
    have hcq : (x.toNat % 2 ^ w + y.toNat % 2 ^ w) / 2 ^ w < 2 := by
      rw [Nat.div_lt_iff_lt_mul hpos]; omega
    revert hxq hyq hcq
    generalize x.toNat / 2 ^ w = a; generalize y.toNat / 2 ^ w = b
    generalize (x.toNat % 2 ^ w + y.toNat % 2 ^ w) / 2 ^ w = c
    intro ha hb hc
    match a, b, c with
    | 0, 0, 0 | 0, 0, 1 | 0, 1, 0 | 0, 1, 1
    | 1, 0, 0 | 1, 0, 1 | 1, 1, 0 | 1, 1, 1 => decide

end SAL.Simd
