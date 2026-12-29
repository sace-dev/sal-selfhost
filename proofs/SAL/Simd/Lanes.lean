/-!
# Bit-Exact 128-Bit SIMD Register Packing, Lane Extraction & Bitwise Equivalence
-/

namespace SAL.Simd

def pack4u32 (l0 l1 l2 l3 : BitVec 32) : BitVec 128 := ((l3 ++ l2) ++ (l1 ++ l0)).cast (by decide)
def lane4u32 (v : BitVec 128) (i : Fin 4) : BitVec 32 := v.extractLsb' (i.val * 32) 32
def pack2u64 (l0 l1 : BitVec 64) : BitVec 128 := (l1 ++ l0).cast (by decide)
def lane2u64 (v : BitVec 128) (i : Fin 2) : BitVec 64 := v.extractLsb' (i.val * 64) 64
def lane16u8 (v : BitVec 128) (i : Fin 16) : BitVec 8 := v.extractLsb' (i.val * 8) 8
def simdSelect128 (m a b : BitVec 128) : BitVec 128 := (a &&& m) ||| (b &&& ~~~m)
def scalarSelect {w : Nat} (m a b : BitVec w) : BitVec w := (a &&& m) ||| (b &&& ~~~m)

theorem lane4u32_pack4u32 (l0 l1 l2 l3 : BitVec 32) :
    lane4u32 (pack4u32 l0 l1 l2 l3) ⟨0, by omega⟩ = l0 ∧
    lane4u32 (pack4u32 l0 l1 l2 l3) ⟨1, by omega⟩ = l1 ∧
    lane4u32 (pack4u32 l0 l1 l2 l3) ⟨2, by omega⟩ = l2 ∧
    lane4u32 (pack4u32 l0 l1 l2 l3) ⟨3, by omega⟩ = l3 := by
  refine ⟨?_, ?_, ?_, ?_⟩ <;>
  · ext k hk
    simp only [← BitVec.getLsbD_eq_getElem, lane4u32, pack4u32, BitVec.getLsbD_extractLsb',
               BitVec.getLsbD_cast, BitVec.getLsbD_append, hk, decide_true, Bool.true_and]
    repeat (split <;> try omega)
    all_goals (congr 1; omega)

theorem pack4u32_eta (v : BitVec 128) :
    pack4u32 (lane4u32 v ⟨0, by omega⟩) (lane4u32 v ⟨1, by omega⟩)
             (lane4u32 v ⟨2, by omega⟩) (lane4u32 v ⟨3, by omega⟩) = v := by
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, pack4u32, lane4u32, BitVec.getLsbD_cast,
             BitVec.getLsbD_append, BitVec.getLsbD_extractLsb']
  by_cases h1 : k < 32
  · have h64 : k < 64 := by omega
    simp [h1, h64]
  · by_cases h2 : k < 64
    · simp [h1, h2, show k - 32 < 32 by omega]; congr 1; omega
    · by_cases h3 : k < 96
      · simp [h2, show k - 64 < 32 by omega]; congr 1; omega
      · simp [h2, show ¬ (k - 64 < 32) by omega, show k - 64 - 32 < 32 by omega]; congr 1; omega

theorem lane2u64_pack2u64 (l0 l1 : BitVec 64) :
    lane2u64 (pack2u64 l0 l1) ⟨0, by omega⟩ = l0 ∧
    lane2u64 (pack2u64 l0 l1) ⟨1, by omega⟩ = l1 := by
  refine ⟨?_, ?_⟩ <;>
  · ext k hk
    simp only [← BitVec.getLsbD_eq_getElem, lane2u64, pack2u64, BitVec.getLsbD_extractLsb',
               BitVec.getLsbD_cast, BitVec.getLsbD_append, hk, decide_true, Bool.true_and]
    split <;> (try omega) <;> (congr 1; omega)

theorem pack2u64_eta (v : BitVec 128) :
    pack2u64 (lane2u64 v ⟨0, by omega⟩) (lane2u64 v ⟨1, by omega⟩) = v := by
  ext k hk
  simp only [← BitVec.getLsbD_eq_getElem, pack2u64, lane2u64, BitVec.getLsbD_cast,
             BitVec.getLsbD_append, BitVec.getLsbD_extractLsb']
  by_cases h1 : k < 64
  · simp [h1]
  · simp [h1, show k - 64 < 64 by omega]; congr 1; omega

theorem simd128_and_lane4u32 (a b : BitVec 128) (i : Fin 4) :
    lane4u32 (a &&& b) i = lane4u32 a i &&& lane4u32 b i := by ext k hk; simp [lane4u32]

theorem simd128_or_lane4u32 (a b : BitVec 128) (i : Fin 4) :
    lane4u32 (a ||| b) i = lane4u32 a i ||| lane4u32 b i := by ext k hk; simp [lane4u32]

theorem simd128_xor_lane4u32 (a b : BitVec 128) (i : Fin 4) :
    lane4u32 (a ^^^ b) i = lane4u32 a i ^^^ lane4u32 b i := by ext k hk; simp [lane4u32]

theorem simd128_not_lane4u32 (a : BitVec 128) (i : Fin 4) :
    lane4u32 (~~~a) i = ~~~(lane4u32 a i) := by
  ext k hk; simp [← BitVec.getLsbD_eq_getElem, lane4u32, hk, show i.val * 32 + k < 128 by omega]

theorem simd128_select_lane4u32 (m a b : BitVec 128) (i : Fin 4) :
    lane4u32 (simdSelect128 m a b) i = scalarSelect (lane4u32 m i) (lane4u32 a i) (lane4u32 b i) := by
  ext k hk; simp [← BitVec.getLsbD_eq_getElem, simdSelect128, scalarSelect, lane4u32, hk, show i.val * 32 + k < 128 by omega]

theorem simd128_and_lane2u64 (a b : BitVec 128) (i : Fin 2) :
    lane2u64 (a &&& b) i = lane2u64 a i &&& lane2u64 b i := by ext k hk; simp [lane2u64]

theorem simd128_xor_lane2u64 (a b : BitVec 128) (i : Fin 2) :
    lane2u64 (a ^^^ b) i = lane2u64 a i ^^^ lane2u64 b i := by ext k hk; simp [lane2u64]

theorem simd128_select_lane2u64 (m a b : BitVec 128) (i : Fin 2) :
    lane2u64 (simdSelect128 m a b) i = scalarSelect (lane2u64 m i) (lane2u64 a i) (lane2u64 b i) := by
  ext k hk; simp [← BitVec.getLsbD_eq_getElem, simdSelect128, scalarSelect, lane2u64, hk, show i.val * 64 + k < 128 by omega]

theorem simd128_and_lane16u8 (a b : BitVec 128) (i : Fin 16) :
    lane16u8 (a &&& b) i = lane16u8 a i &&& lane16u8 b i := by ext k hk; simp [lane16u8]

theorem simd128_or_lane16u8 (a b : BitVec 128) (i : Fin 16) :
    lane16u8 (a ||| b) i = lane16u8 a i ||| lane16u8 b i := by ext k hk; simp [lane16u8]

theorem simd128_xor_lane16u8 (a b : BitVec 128) (i : Fin 16) :
    lane16u8 (a ^^^ b) i = lane16u8 a i ^^^ lane16u8 b i := by ext k hk; simp [lane16u8]

theorem simd128_select_lane16u8 (m a b : BitVec 128) (i : Fin 16) :
    lane16u8 (simdSelect128 m a b) i = scalarSelect (lane16u8 m i) (lane16u8 a i) (lane16u8 b i) := by
  ext k hk; simp [← BitVec.getLsbD_eq_getElem, simdSelect128, scalarSelect, lane16u8, hk, show i.val * 8 + k < 128 by omega]

end SAL.Simd
