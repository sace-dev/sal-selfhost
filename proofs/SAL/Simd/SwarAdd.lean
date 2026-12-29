import SAL.Simd.Lanes
import SAL.Simd.SwarScalar

/-!
# SWAR Carry-Isolated Packed Wrapping Addition (`Vec2u64`)

Proves bit-exact equivalence between single-register 128-bit SWAR masked addition
and lane-by-lane wrapping scalar addition (zero cross-lane carry bleed).
-/

namespace SAL.Simd

def maskLow63 : BitVec 128 :=
  pack2u64 (BitVec.ofNat 64 (2 ^ 63 - 1)) (BitVec.ofNat 64 (2 ^ 63 - 1))

def maskHigh64 : BitVec 128 :=
  pack2u64 (BitVec.ofNat 64 (2 ^ 63)) (BitVec.ofNat 64 (2 ^ 63))

def swarAdd2u64 (a b : BitVec 128) : BitVec 128 :=
  ((a &&& maskLow63) + (b &&& maskLow63)) ^^^ ((a ^^^ b) &&& maskHigh64)

private theorem toNat_pack2u64 (l0 l1 : BitVec 64) :
    (pack2u64 l0 l1).toNat = l1.toNat * 2 ^ 64 + l0.toNat := by
  simp only [pack2u64, BitVec.toNat_cast, BitVec.toNat_append, Nat.shiftLeft_eq]
  apply Nat.eq_of_testBit_eq; intro k
  rw [Nat.testBit_or, Nat.mul_comm l1.toNat (2 ^ 64), Nat.testBit_two_pow_mul,
      Nat.testBit_two_pow_mul_add _ l0.isLt]
  by_cases hlt : k < 64
  · have hge : ¬ (64 ≤ k) := by omega
    simp [hlt, hge]
  · have hge : 64 ≤ k := by omega
    have h0lt : l0.toNat < 2 ^ k := Nat.lt_of_lt_of_le l0.isLt (Nat.pow_le_pow_right (by omega) hge)
    have h0bit : l0.toNat.testBit k = false := by
      rw [Nat.testBit_eq_decide_div_mod_eq, Nat.div_eq_of_lt h0lt]; decide
    simp [hlt, hge, h0bit]

private theorem pack2u64_add_no_carry (a0 a1 b0 b1 : BitVec 64)
    (h0 : a0.toNat + b0.toNat < 2 ^ 64) :
    pack2u64 a0 a1 + pack2u64 b0 b1 = pack2u64 (a0 + b0) (a1 + b1) := by
  apply BitVec.eq_of_toNat_eq
  rw [BitVec.toNat_add, toNat_pack2u64, toNat_pack2u64, toNat_pack2u64,
      BitVec.toNat_add, BitVec.toNat_add, Nat.mod_eq_of_lt h0]
  have ha1 := a1.isLt; have hb1 := b1.isLt
  have hpow : (2 : Nat) ^ 128 = 2 ^ 64 * 2 ^ 64 := by decide
  rw [hpow]; omega

private theorem masked63_lt (v : BitVec 128) :
    (lane2u64 (v &&& maskLow63) ⟨0, by omega⟩).toNat < 2 ^ 63 := by
  rw [simd128_and_lane2u64]
  have hm := (lane2u64_pack2u64 (BitVec.ofNat 64 (2 ^ 63 - 1)) (BitVec.ofNat 64 (2 ^ 63 - 1))).1
  rw [maskLow63, hm, toNat_and_lowMask (w := 63)]
  exact Nat.mod_lt _ (Nat.two_pow_pos 63)

theorem swarAdd2u64_lane (a b : BitVec 128) (i : Fin 2) :
    lane2u64 (swarAdd2u64 a b) i = lane2u64 a i + lane2u64 b i := by
  have ha0 := masked63_lt a
  have hb0 := masked63_lt b
  have hadd : (a &&& maskLow63) + (b &&& maskLow63) =
      pack2u64 (lane2u64 (a &&& maskLow63) ⟨0, by omega⟩ + lane2u64 (b &&& maskLow63) ⟨0, by omega⟩)
               (lane2u64 (a &&& maskLow63) ⟨1, by omega⟩ + lane2u64 (b &&& maskLow63) ⟨1, by omega⟩) := by
    have h3 := pack2u64_add_no_carry
      (lane2u64 (a &&& maskLow63) ⟨0, by omega⟩) (lane2u64 (a &&& maskLow63) ⟨1, by omega⟩)
      (lane2u64 (b &&& maskLow63) ⟨0, by omega⟩) (lane2u64 (b &&& maskLow63) ⟨1, by omega⟩)
      (by omega)
    rw [pack2u64_eta, pack2u64_eta] at h3
    exact h3
  unfold swarAdd2u64
  rw [simd128_xor_lane2u64, simd128_and_lane2u64, simd128_xor_lane2u64, hadd]
  rcases i with ⟨i, hi⟩
  have hloM := lane2u64_pack2u64 (BitVec.ofNat 64 (2 ^ 63 - 1)) (BitVec.ofNat 64 (2 ^ 63 - 1))
  have hhiM := lane2u64_pack2u64 (BitVec.ofNat 64 (2 ^ 63)) (BitVec.ofNat 64 (2 ^ 63))
  have hpk := lane2u64_pack2u64
    (lane2u64 (a &&& maskLow63) ⟨0, by omega⟩ + lane2u64 (b &&& maskLow63) ⟨0, by omega⟩)
    (lane2u64 (a &&& maskLow63) ⟨1, by omega⟩ + lane2u64 (b &&& maskLow63) ⟨1, by omega⟩)
  match i, hi with
  | 0, _ =>
    rw [hpk.1, maskHigh64, hhiM.1, simd128_and_lane2u64, simd128_and_lane2u64, maskLow63, hloM.1]
    exact swar_scalar_eq (w := 63) (lane2u64 a ⟨0, by omega⟩) (lane2u64 b ⟨0, by omega⟩)
  | 1, _ =>
    rw [hpk.2, maskHigh64, hhiM.2, simd128_and_lane2u64, simd128_and_lane2u64, maskLow63, hloM.2]
    exact swar_scalar_eq (w := 63) (lane2u64 a ⟨1, by omega⟩) (lane2u64 b ⟨1, by omega⟩)

end SAL.Simd
