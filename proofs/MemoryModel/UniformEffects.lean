-- Pure body / ambient state / orthogonal `unsafe` nesting and closure frame model.

import MemoryModel.UniformStore

namespace SalUniformSemantics

inductive Body where
  | pureOp
  | readGlobal (id : Nat)
  | writeGlobal (id : Nat)
  | readTls (id : Nat)
  | writeTls (id : Nat)
  | callHw (op : Nat)
  | unsafeBlock (inner : Body)
  | seq (first second : Body)
  | branch (thenB elseB : Body)
  deriving DecidableEq, Repr

def nestUnsafe : Nat → Body → Body
  | 0, b => b
  | n + 1, b => .unsafeBlock (nestUnsafe n b)

def checkBody (declaredHw : Bool) (unsafeDepth : Nat) : Body → Bool
  | .pureOp => true
  | .readGlobal _ => declaredHw
  | .writeGlobal _ => declaredHw
  | .readTls _ => declaredHw
  | .writeTls _ => declaredHw
  | .callHw _ => declaredHw
  | .unsafeBlock inner => checkBody declaredHw (unsafeDepth + 1) inner
  | .seq a b => checkBody declaredHw unsafeDepth a && checkBody declaredHw unsafeDepth b
  | .branch a b => checkBody declaredHw unsafeDepth a && checkBody declaredHw unsafeDepth b

def usesAmbientOrHw : Body → Bool
  | .pureOp => false
  | .readGlobal _ => true
  | .writeGlobal _ => true
  | .readTls _ => true
  | .writeTls _ => true
  | .callHw _ => true
  | .unsafeBlock inner => usesAmbientOrHw inner
  | .seq a b => usesAmbientOrHw a || usesAmbientOrHw b
  | .branch a b => usesAmbientOrHw a || usesAmbientOrHw b

structure Closure where
  captureSources : List BindingId
  captureLocals : List BindingId
  editParams : List BindingId
  body : List Stmt

def stmtTarget : Stmt → List BindingId
  | .assign x _ => [x]
  | .mutateField x _ _ => [x]
  | .cowCopy _ dst _ => [dst]
  | .editCall x _ _ => [x]
  | .takeMove src dst _ => [src, dst]

def bodyOnlyTargets (allowed : BindingId → Prop) (stmts : List Stmt) : Prop :=
  ∀ s ∈ stmts, ∀ b ∈ stmtTarget s, allowed b

def installCaptures (s : CowStore) : List (BindingId × BindingId) → Option CowStore
  | [] => some s
  | (src, localId) :: rest =>
      match cowStep s (.cowCopy src localId .let_) with
      | some s' => installCaptures s' rest
      | none => none

def invokeClosure (s : CowStore) (cl : Closure) : Option CowStore :=
  match installCaptures s (List.zip cl.captureSources cl.captureLocals) with
  | some s1 => cowStepMany s1 cl.body
  | none => none

end SalUniformSemantics
