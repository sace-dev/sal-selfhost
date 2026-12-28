-- Representation-dispatched access policies, kernel correspondence, and conflict lemmas.

import MemoryModel.UniformTypes

namespace SalUniformSemantics

def checkScalarAccess (m : BindingMeta) (path : PlacePath) (op : AccessOp) : Bool :=
  match op with
  | .read => m.state == .live
  | .write | .edit =>
      (m.perm == .var_) && (m.mode == .owned || m.mode == .edit_) &&
      (m.state == .live) && (m.readers == 0)
  | .take =>
      (m.mode == .owned || m.mode == .take_) &&
      (m.state == .live) && (m.readers == 0) && path.isEmpty && !m.hasDeferredConflict

def checkAggregateAccess (m : BindingMeta) (path : PlacePath) (op : AccessOp) : Bool :=
  match op with
  | .read => m.state == .live
  | .write | .edit =>
      (m.state == .live) && (m.readers == 0) &&
      (m.perm == .var_) && (m.mode == .owned || m.mode == .edit_)
  | .take =>
      path.isEmpty && !m.hasDeferredConflict &&
      (m.state == .live) && (m.readers == 0) && (m.mode == .owned || m.mode == .take_)

def checkCowHandleAccess (m : BindingMeta) (path : PlacePath) (op : AccessOp) : Bool :=
  match op with
  | .read => m.state == .live
  | .write | .edit =>
      (m.readers == 0) && (m.perm == .var_) &&
      (m.mode == .owned || m.mode == .edit_) && (m.state == .live)
  | .take =>
      (m.readers == 0) && !m.hasDeferredConflict && path.isEmpty &&
      (m.mode == .owned || m.mode == .take_) && (m.state == .live)

def canAccessByCategory (cat : TypeCategory) (m : BindingMeta) (path : PlacePath) (op : AccessOp) : Bool :=
  match cat with
  | .scalar => checkScalarAccess m path op
  | .record | .choice | .array => checkAggregateAccess m path op
  | .list | .map | .set | .bytes | .queue | .pool => checkCowHandleAccess m path op
  | .generic =>
      checkScalarAccess m path op && checkAggregateAccess m path op && checkCowHandleAccess m path op

def canAccessWithType (m : BindingMeta) (path : PlacePath) (op : AccessOp) (cat : TypeCategory) : Bool :=
  canAccessByCategory cat m path op

theorem canAccessByCategory_eq_canAccess
    (cat : TypeCategory) (m : BindingMeta) (path : PlacePath) (op : AccessOp) :
    canAccessByCategory cat m path op = canAccess m path op := by
  cases cat <;> cases op <;>
    simp [canAccessByCategory, checkScalarAccess, checkAggregateAccess, checkCowHandleAccess,
      canAccess, Bool.and_assoc, Bool.and_left_comm, Bool.and_comm]

structure KernelPlaceBinding where
  mutability : BindingPerm
  ownership : OwnershipMode
  deriving DecidableEq, Repr

def WellFormedBinding (b : KernelPlaceBinding) : Prop :=
  b.ownership = .owned ∨
  (b.ownership = .read_ ∧ b.mutability = .let_) ∨
  (b.ownership = .edit_ ∧ b.mutability = .var_) ∨
  (b.ownership = .take_ ∧ b.mutability = .let_)

inductive KernelAccessMode where
  | modeRead | modeEdit | modeTake
  deriving DecidableEq, Repr

inductive KernelPlaceVerdict where
  | verdictAllow | verdictRejectImmutable | verdictRejectBorrowedTake
  deriving DecidableEq, Repr

def kernelDecidePlaceAccess (b : KernelPlaceBinding) (req : KernelAccessMode) : KernelPlaceVerdict :=
  match req with
  | .modeRead => .verdictAllow
  | .modeEdit =>
      if b.mutability == .var_ && (b.ownership == .owned || b.ownership == .edit_)
      then .verdictAllow else .verdictRejectImmutable
  | .modeTake =>
      if b.ownership == .owned || b.ownership == .take_
      then .verdictAllow else .verdictRejectBorrowedTake

def kernelModeToOp : KernelAccessMode → AccessOp
  | .modeRead => .read
  | .modeEdit => .edit
  | .modeTake => .take

theorem canAccess_matches_mvs_kernel_all (b : KernelPlaceBinding) (req : KernelAccessMode) :
    canAccess { perm := b.mutability, mode := b.ownership, state := .live,
                readers := 0, hasDeferredConflict := false } [] (kernelModeToOp req) =
    (kernelDecidePlaceAccess b req == .verdictAllow) := by
  rcases b with ⟨perm, own⟩
  cases req <;> cases perm <;> cases own <;> decide

theorem isPrefix_refl (p : PlacePath) : isPrefix p p = true := by
  induction p with
  | nil => rfl
  | cons x xs ih => simp [isPrefix, ih]

theorem pathsOverlap_refl (p : PlacePath) : pathsOverlap p p = true := by
  simp [pathsOverlap, isPrefix_refl]

theorem noConflictsBool_iff (xs : List (BindingId × PlacePath × AccessOp)) :
    noConflictsBool xs = true ↔ NoConflicts xs := by
  induction xs with
  | nil => simp [noConflictsBool, NoConflicts]
  | cons a rest ih =>
    simp only [noConflictsBool, Bool.and_eq_true, List.all_eq_true, Bool.not_eq_true',
      NoConflicts, List.pairwise_cons, ih]

end SalUniformSemantics
