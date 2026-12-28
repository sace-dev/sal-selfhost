-- Builtin vs user call-argument checking, pairwise conflict exclusion, and mode coherence.

import MemoryModel.UniformAccess

namespace SalUniformSemantics

structure CallArg where
  binding : BindingId
  meta_ : BindingMeta
  path : PlacePath
  deriving DecidableEq, Repr

inductive BuiltinId where
  | listPush | listGet | mapInsert | custom (id : Nat)
  deriving DecidableEq, Repr

def builtinTargetCategory : BuiltinId → TypeCategory
  | .listPush | .listGet => .list
  | .mapInsert => .map
  | .custom _ => .generic

structure BuiltinSig where
  builtin : BuiltinId
  paramModes : List ParamMode
  deriving DecidableEq, Repr

structure UserSig where
  fnId : Nat
  paramModes : List ParamMode
  deriving DecidableEq, Repr

inductive CallableSig where
  | builtin (sig : BuiltinSig)
  | user (sig : UserSig)
  deriving DecidableEq, Repr

def CallableSig.paramModes : CallableSig → List ParamMode
  | .builtin s => s.paramModes
  | .user s => s.paramModes

def formalToOp : ParamMode → AccessOp
  | .read_ => .read
  | .edit_ => .edit
  | .take_ => .take
  | .owned => .take

def callAccesses (modes : List ParamMode) (args : List CallArg) :
    List (BindingId × PlacePath × AccessOp) :=
  List.zipWith (fun formal arg => (arg.binding, arg.path, formalToOp formal)) modes args

def checkBuiltinCall (sig : BuiltinSig) (args : List CallArg) : Bool :=
  let cat := builtinTargetCategory sig.builtin
  (sig.paramModes.length == args.length) &&
  (List.zipWith (fun formal arg =>
      canAccessByCategory cat arg.meta_ arg.path (formalToOp formal)) sig.paramModes args).all id &&
  noConflictsBool (callAccesses sig.paramModes args)

def checkUserCall (sig : UserSig) (args : List CallArg) : Bool :=
  (sig.paramModes.length == args.length) &&
  (List.zipWith (fun formal arg =>
      canAccess arg.meta_ arg.path (formalToOp formal)) sig.paramModes args).all id &&
  noConflictsBool (callAccesses sig.paramModes args)

def checkCallArgs (sig : CallableSig) (args : List CallArg) : Bool :=
  match sig with
  | .builtin b => checkBuiltinCall b args
  | .user u => checkUserCall u args

theorem zipWith_cat_eq (cat : TypeCategory) (modes : List ParamMode) (args : List CallArg) :
    List.zipWith (fun formal arg => canAccessByCategory cat arg.meta_ arg.path (formalToOp formal)) modes args =
    List.zipWith (fun formal arg => canAccess arg.meta_ arg.path (formalToOp formal)) modes args := by
  induction modes generalizing args with
  | nil => rfl
  | cons m ms ih =>
    cases args with
    | nil => rfl
    | cons a as => simp [List.zipWith, canAccessByCategory_eq_canAccess]

theorem checkBuiltinCall_eq_checkUserCall (b : BuiltinSig) (u : UserSig) (args : List CallArg)
    (hmodes : b.paramModes = u.paramModes) :
    checkBuiltinCall b args = checkUserCall u args := by
  simp only [checkBuiltinCall, checkUserCall, hmodes, zipWith_cat_eq]

theorem checkCallArgs_noConflicts {sig : CallableSig} {args : List CallArg}
    (hok : checkCallArgs sig args = true) :
    NoConflicts (callAccesses sig.paramModes args) := by
  rw [← noConflictsBool_iff]
  cases sig with
  | builtin b => simp only [checkCallArgs, checkBuiltinCall, Bool.and_eq_true] at hok; exact hok.2
  | user u => simp only [checkCallArgs, checkUserCall, Bool.and_eq_true] at hok; exact hok.2

theorem edit_exclusive_aux (b : BindingId) (p1 p2 : PlacePath) (op1 op2 : AccessOp)
    (hov : pathsOverlap p1 p2 = true) (hexcl : op1 ≠ .read ∨ op2 ≠ .read) :
    accessConflicts (b, p1, op1) (b, p2, op2) = true ∧
    ¬ NoConflicts [(b, p1, op1), (b, p2, op2)] ∧
    ∀ (sig : CallableSig) (m1 m2 : BindingMeta) (f1 f2 : ParamMode),
      sig.paramModes = [f1, f2] → formalToOp f1 = op1 → formalToOp f2 = op2 →
      checkCallArgs sig [⟨b, m1, p1⟩, ⟨b, m2, p2⟩] = false := by
  have hconf : accessConflicts (b, p1, op1) (b, p2, op2) = true := by
    simp only [accessConflicts, beq_self_eq_true, hov, Bool.and_true, Bool.true_and,
      Bool.or_eq_true, bne_iff_ne]
    exact hexcl
  have hno : ¬ NoConflicts [(b, p1, op1), (b, p2, op2)] := by
    intro hpw
    have hfalse := (List.pairwise_cons.mp hpw).1 (b, p2, op2) List.mem_cons_self
    rw [hconf] at hfalse; cases hfalse
  refine ⟨hconf, hno, ?_⟩
  intro sig m1 m2 f1 f2 hmodes hf1 hf2
  cases hchk : checkCallArgs sig [⟨b, m1, p1⟩, ⟨b, m2, p2⟩] with
  | false => rfl
  | true =>
    have hnc := checkCallArgs_noConflicts hchk
    simp only [callAccesses, hmodes, List.zipWith, hf1, hf2] at hnc
    exact False.elim (hno hnc)

end SalUniformSemantics
