-- Eager-copy reference store and physical CoW store with unobservable uniqueness bit.

import MemoryModel.UniformTypes

namespace SalUniformSemantics

abbrev EagerStore := BindingId → Option (BindingMeta × LogicalVal)

structure CowStore where
  meta_ : BindingId → Option BindingMeta
  handle : BindingId → Option HeapId
  heap : HeapId → Option LogicalVal
  isUnique : HeapId → Bool
  nextHeapId : HeapId

def evalLogical (s : CowStore) (b : BindingId) : Option LogicalVal :=
  match s.handle b with
  | some h => s.heap h
  | none => none

def toEager (s : CowStore) : EagerStore :=
  fun b =>
    match s.meta_ b, evalLogical s b with
    | some m, some v => some (m, v)
    | _, _ => none

structure CowWF (s : CowStore) : Prop where
  metaIffHandle : ∀ b, (s.meta_ b).isSome ↔ (s.handle b).isSome
  nextFresh : ∀ h, s.nextHeapId ≤ h → s.heap h = none
  handlesValid : ∀ b h, s.handle b = some h → h < s.nextHeapId ∧ (s.heap h).isSome
  uniqueSound : ∀ h, s.isUnique h = true → ∀ b1 b2, s.handle b1 = some h → s.handle b2 = some h → b1 = b2

inductive Stmt where
  | assign (target : BindingId) (val : LogicalVal)
  | mutateField (target : BindingId) (path : PlacePath) (val : LogicalVal)
  | cowCopy (src dst : BindingId) (perm : BindingPerm)
  | editCall (target : BindingId) (path : PlacePath) (f : LogicalVal → LogicalVal)
  | takeMove (src dst : BindingId) (perm : BindingPerm)

def freshOwnedMeta (perm : BindingPerm) : BindingMeta :=
  { perm := perm, mode := .owned, state := .live, readers := 0, hasDeferredConflict := false }

def cowWriteVal (s : CowStore) (x : BindingId) (h : HeapId) (newVal : LogicalVal) : CowStore :=
  if s.isUnique h then
    { s with heap := fun hid => if hid == h then some newVal else s.heap hid }
  else
    let hNew := s.nextHeapId
    { s with
      handle := fun b => if b == x then some hNew else s.handle b
      heap := fun hid => if hid == hNew then some newVal else s.heap hid
      isUnique := fun hid => if hid == hNew then true else s.isUnique hid
      nextHeapId := hNew + 1 }

def cowStep (s : CowStore) : Stmt → Option CowStore
  | .assign x v =>
      match s.meta_ x, s.handle x with
      | some m, some h =>
          match s.heap h with
          | some _ => if canAccess m [] .write then some (cowWriteVal s x h v) else none
          | none => none
      | _, _ => none
  | .mutateField x path v =>
      match s.meta_ x, s.handle x with
      | some m, some h =>
          match s.heap h with
          | some cur => if canAccess m path .write then some (cowWriteVal s x h (updatePath cur path v)) else none
          | none => none
      | _, _ => none
  | .cowCopy src dst perm =>
      match s.meta_ src, s.handle src, s.meta_ dst with
      | some m, some h, none =>
          if canAccess m [] .read then
            some { s with
              meta_ := fun b => if b == dst then some (freshOwnedMeta perm) else s.meta_ b
              handle := fun b => if b == dst then some h else s.handle b
              isUnique := fun hid => if hid == h then false else s.isUnique hid }
          else none
      | _, _, _ => none
  | .editCall x path f =>
      match s.meta_ x, s.handle x with
      | some m, some h =>
          match s.heap h with
          | some cur => if canAccess m path .edit then some (cowWriteVal s x h (updatePath cur path (f cur))) else none
          | none => none
      | _, _ => none
  | .takeMove src dst perm =>
      match s.meta_ src, s.handle src, s.meta_ dst with
      | some m, some h, none =>
          if canAccess m [] .take then
            some { s with
              meta_ := fun b =>
                if b == dst then some (freshOwnedMeta perm)
                else if b == src then some { m with state := .moved }
                else s.meta_ b
              handle := fun b => if b == dst then some h else s.handle b
              isUnique := fun hid => if hid == h then false else s.isUnique hid }
          else none
      | _, _, _ => none

def cowStepMany (s : CowStore) : List Stmt → Option CowStore
  | [] => some s
  | st :: rest => match cowStep s st with | some s' => cowStepMany s' rest | none => none

end SalUniformSemantics
