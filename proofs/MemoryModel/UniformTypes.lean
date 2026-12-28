-- Unbounded types, paths, permissions, and logical values for SAL semantic uniformity.

namespace SalUniformSemantics

abbrev BindingId := Nat
abbrev FieldId := Nat
abbrev HeapId := Nat
abbrev ResourceId := Nat
abbrev PlacePath := List FieldId

inductive TypeCategory where
  | scalar | record | choice | array | list | map | set | bytes | queue | pool | generic
  deriving DecidableEq, Repr

inductive BindingPerm where
  | let_ | var_
  deriving DecidableEq, Repr

inductive OwnershipMode where
  | owned | read_ | edit_ | take_
  deriving DecidableEq, Repr

abbrev ParamMode := OwnershipMode

inductive Lifecycle where
  | live | moved | editBorrowed (path : PlacePath)
  deriving DecidableEq, Repr

inductive AccessOp where
  | read | write | edit | take
  deriving DecidableEq, Repr

structure BindingMeta where
  perm : BindingPerm
  mode : OwnershipMode
  state : Lifecycle
  readers : Nat
  hasDeferredConflict : Bool
  deriving DecidableEq, Repr

def isPrefix : PlacePath → PlacePath → Bool
  | [], _ => true
  | _ :: _, [] => false
  | a :: as, b :: bs => (a == b) && isPrefix as bs

def pathsOverlap (p q : PlacePath) : Bool :=
  isPrefix p q || isPrefix q p

def accessConflicts (a1 a2 : BindingId × PlacePath × AccessOp) : Bool :=
  (a1.1 == a2.1) && pathsOverlap a1.2.1 a2.2.1 && (a1.2.2 != .read || a2.2.2 != .read)

def NoConflicts (active : List (BindingId × PlacePath × AccessOp)) : Prop :=
  List.Pairwise (fun a b => accessConflicts a b = false) active

def noConflictsBool : List (BindingId × PlacePath × AccessOp) → Bool
  | [] => true
  | a :: rest => rest.all (fun b => !accessConflicts a b) && noConflictsBool rest

def canAccess (m : BindingMeta) (path : PlacePath) (op : AccessOp) : Bool :=
  match op with
  | .read => m.state == .live
  | .write | .edit =>
      (m.perm == .var_) && (m.mode == .owned || m.mode == .edit_) &&
      (m.state == .live) && (m.readers == 0)
  | .take =>
      (m.mode == .owned || m.mode == .take_) &&
      (m.state == .live) && (m.readers == 0) &&
      path.isEmpty && !m.hasDeferredConflict

inductive LogicalVal where
  | atom (val : Nat)
  | node (fields : FieldId → LogicalVal)

def updatePath (v : LogicalVal) (path : PlacePath) (newVal : LogicalVal) : LogicalVal :=
  match path with
  | [] => newVal
  | f :: fs =>
      match v with
      | .atom _ => .node (fun k => if k == f then updatePath (.atom 0) fs newVal else .atom 0)
      | .node m => .node (fun k => if k == f then updatePath (m f) fs newVal else m k)

end SalUniformSemantics
