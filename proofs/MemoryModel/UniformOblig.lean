-- Unbounded Result-obligation tracking with monotonic freshness and linear-payload coupling.

import MemoryModel.UniformTypes

namespace SalUniformSemantics

abbrev ResultId := Nat

inductive HandleKind where
  | match_ | try_ | return_ | totalRecover | explicitDiscard
  deriving DecidableEq, Repr

structure ResultEntry where
  id : ResultId
  payload : Option ResourceId
  deriving DecidableEq, Repr

structure ObligState where
  nextResultId : ResultId
  resultObligs : List ResultEntry
  mustObligs : List ResourceId
  deriving DecidableEq, Repr

inductive ObligStep where
  | produceResult (payload : Option ResourceId)
  | handleResult (rid : ResultId) (how : HandleKind)
  | ignoreResult (rid : ResultId)
  | consumeMust (res : ResourceId)
  deriving DecidableEq, Repr

def ObligWF (st : ObligState) : Prop :=
  (∀ e ∈ st.resultObligs, e.id < st.nextResultId) ∧
  (st.resultObligs.map ResultEntry.id).Nodup ∧
  st.mustObligs.Nodup

def emptyObligState : ObligState := ⟨0, [], []⟩

def stepOblig (st : ObligState) : ObligStep → Option ObligState
  | .produceResult none =>
      some { st with
        nextResultId := st.nextResultId + 1,
        resultObligs := ⟨st.nextResultId, none⟩ :: st.resultObligs }
  | .produceResult (some res) =>
      if st.mustObligs.contains res then none
      else some {
        nextResultId := st.nextResultId + 1,
        resultObligs := ⟨st.nextResultId, some res⟩ :: st.resultObligs,
        mustObligs := res :: st.mustObligs }
  | .handleResult rid how =>
      match st.resultObligs.find? (fun e => e.id == rid) with
      | none => none
      | some entry =>
          if how == .explicitDiscard && entry.payload.isSome then none
          else some { st with resultObligs := st.resultObligs.filter (fun e => e.id != rid) }
  | .ignoreResult rid =>
      match st.resultObligs.find? (fun e => e.id == rid) with
      | none => none
      | some entry =>
          if entry.payload.isSome then none
          else some { st with resultObligs := st.resultObligs.filter (fun e => e.id != rid) }
  | .consumeMust res =>
      if st.mustObligs.contains res then
        some { st with mustObligs := st.mustObligs.filter (· != res) }
      else none

def stepObligMany (st : ObligState) : List ObligStep → Option ObligState
  | [] => some st
  | s :: rest =>
      match stepOblig st s with
      | none => none
      | some st' => stepObligMany st' rest

def resultDischargedInTrace (rid : ResultId) (trace : List ObligStep) : Prop :=
  (∃ how : HandleKind, ObligStep.handleResult rid how ∈ trace) ∨
  ObligStep.ignoreResult rid ∈ trace

theorem filter_map_nodup {α β : Type} (f : α → β) (p : α → Bool) {xs : List α}
    (h : (xs.map f).Nodup) : ((xs.filter p).map f).Nodup := by
  induction xs with
  | nil => exact List.nodup_nil
  | cons x rest ih =>
    simp only [List.map_cons, List.nodup_cons] at h
    simp only [List.filter_cons]
    split
    · simp only [List.map_cons, List.nodup_cons]
      refine ⟨fun hmem => h.1 ?_, ih h.2⟩
      rcases List.mem_map.mp hmem with ⟨y, hy, hfy⟩
      exact List.mem_map.mpr ⟨y, (List.mem_filter.mp hy).1, hfy⟩
    · exact ih h.2

theorem find_result_of_mem {xs : List ResultEntry} {e : ResultEntry}
    (hnodup : (xs.map ResultEntry.id).Nodup) (hmem : e ∈ xs) :
    xs.find? (fun x => x.id == e.id) = some e := by
  induction xs with
  | nil => cases hmem
  | cons x rest ih =>
    simp only [List.map_cons, List.nodup_cons, List.mem_map] at hnodup
    rcases List.mem_cons.mp hmem with rfl | hrest
    · simp [List.find?]
    · have hne : x.id ≠ e.id := fun heq => hnodup.1 ⟨e, hrest, heq.symm⟩
      simp [List.find?, beq_false_of_ne hne, ih hnodup.2 hrest]

end SalUniformSemantics
