-- Resource-identity ledger separate from variable names for linear `must` conservation.

import MemoryModel.UniformTypes

namespace SalUniformSemantics

inductive ResourceLoc where
  | localVar (b : BindingId)
  | preTryTemp (tempId : Nat)
  | closureEnv (closureId : Nat)
  | deferred (deferId : Nat) (unconditional : Bool)
  | returned
  | transferred
  | consumed
  deriving DecidableEq, Repr

def isActiveLoc : ResourceLoc → Bool
  | .localVar _ => true
  | .preTryTemp _ => true
  | .closureEnv _ => true
  | .deferred _ false => true
  | _ => false

def isConservedLoc : ResourceLoc → Bool
  | .consumed => true
  | .returned => true
  | .transferred => true
  | .deferred _ true => true
  | _ => false

structure ResourceLedger where
  loc : ResourceId → Option ResourceLoc
  consumeCount : ResourceId → Nat

def emptyLedger : ResourceLedger :=
  { loc := fun _ => none, consumeCount := fun _ => 0 }

inductive ResourceStep where
  | alloc (r : ResourceId) (dst : ResourceLoc)
  | move (r : ResourceId) (dst : ResourceLoc)
  | consume (r : ResourceId)
  | returnRes (r : ResourceId)
  | transferRes (r : ResourceId)
  | deferUncond (r : ResourceId) (deferId : Nat)
  deriving DecidableEq, Repr

def stepResource (l : ResourceLedger) : ResourceStep → Option ResourceLedger
  | .alloc r dst =>
      if (l.loc r).isNone && isActiveLoc dst then
        some { l with loc := fun id => if id == r then some dst else l.loc id }
      else none
  | .move r dst =>
      match l.loc r with
      | some cur =>
          if isActiveLoc cur && isActiveLoc dst then
            some { l with loc := fun id => if id == r then some dst else l.loc id }
          else none
      | none => none
  | .consume r =>
      match l.loc r with
      | some cur =>
          if isActiveLoc cur then
            some {
              loc := fun id => if id == r then some .consumed else l.loc id
              consumeCount := fun id => if id == r then l.consumeCount id + 1 else l.consumeCount id
            }
          else none
      | none => none
  | .returnRes r =>
      match l.loc r with
      | some cur =>
          if isActiveLoc cur then
            some { l with loc := fun id => if id == r then some .returned else l.loc id }
          else none
      | none => none
  | .transferRes r =>
      match l.loc r with
      | some cur =>
          if isActiveLoc cur then
            some { l with loc := fun id => if id == r then some .transferred else l.loc id }
          else none
      | none => none
  | .deferUncond r d =>
      match l.loc r with
      | some cur =>
          if isActiveLoc cur then
            some { l with loc := fun id => if id == r then some (.deferred d true) else l.loc id }
          else none
      | none => none

def stepResourceMany (l : ResourceLedger) : List ResourceStep → Option ResourceLedger
  | [] => some l
  | s :: rest => match stepResource l s with | some l' => stepResourceMany l' rest | none => none

def LedgerWF (l : ResourceLedger) : Prop :=
  ∀ r,
    (l.loc r = none → l.consumeCount r = 0) ∧
    (l.loc r = some .consumed → l.consumeCount r = 1) ∧
    (∀ loc, l.loc r = some loc → loc ≠ .consumed → l.consumeCount r = 0)

def NormalExitValid (l : ResourceLedger) : Prop :=
  ∀ r loc, l.loc r = some loc → isConservedLoc loc = true

theorem emptyLedger_wf : LedgerWF emptyLedger := by
  intro r; refine ⟨fun _ => rfl, ?_, ?_⟩ <;> simp [emptyLedger]

end SalUniformSemantics
