-- Range helpers for move and shift operations.
import MemoryModel.Types

namespace SalMemoryModel

def readFilledRange {Val : Type} (slots : List (SlotState Val)) (start : Nat) :
    Nat → Option (List Val)
  | 0 => some []
  | count + 1 =>
    match slots[start]? with
    | some (.filled v) => (readFilledRange slots (start + 1) count).map (v :: ·)
    | _ => none

def clearRange {Val : Type} (slots : List (SlotState Val)) (start : Nat) :
    Nat → List (SlotState Val)
  | 0 => slots
  | count + 1 => clearRange (slots.set start .empty) (start + 1) count

def rangeAllEmpty {Val : Type} (slots : List (SlotState Val)) (start : Nat) : Nat → Bool
  | 0 => true
  | count + 1 =>
    match slots[start]? with
    | some .empty => rangeAllEmpty slots (start + 1) count
    | _ => false

def writeRange {Val : Type} (slots : List (SlotState Val)) (start : Nat) :
    List Val → List (SlotState Val)
  | [] => slots
  | v :: rest => writeRange (slots.set start (.filled v)) (start + 1) rest

end SalMemoryModel
