-- Unbounded Lean 4 formal proofs of SAL semantic uniformity (PR #66 Wave U2-A).
-- Complete proofs using only the three standard Lean 4 foundations.

import MemoryModel.UniformCalls
import MemoryModel.UniformSemanticsAux
import MemoryModel.UniformPathCommute

namespace SalUniformSemantics

theorem permission_representation_independent (m : BindingMeta) (path : PlacePath) (op : AccessOp)
    (t1 t2 : TypeCategory) : canAccessWithType m path op t1 = canAccessWithType m path op t2 := by
  rw [canAccessWithType, canAccessWithType, canAccessByCategory_eq_canAccess, canAccessByCategory_eq_canAccess]

theorem canAccess_matches_mvs_kernel (b : KernelPlaceBinding) (req : KernelAccessMode) (_hwf : WellFormedBinding b) :
    canAccess { perm := b.mutability, mode := b.ownership, state := .live,
                readers := 0, hasDeferredConflict := false } [] (kernelModeToOp req) =
    (kernelDecidePlaceAccess b req == .verdictAllow) :=
  canAccess_matches_mvs_kernel_all b req

theorem immutable_rejects_write (m : BindingMeta) (path : PlacePath) (op : AccessOp)
    (himm : m.perm = .let_ ∨ m.mode = .read_ ∨ m.mode = .take_) (hmut : op = .write ∨ op = .edit) :
    canAccess m path op = false := by
  rcases hmut with rfl | rfl <;> (rcases himm with h | h | h <;> simp [canAccess, h])

theorem immutable_take_allowed (m : BindingMeta) (_hlet : m.perm = .let_) (hown : m.mode = .owned)
    (hlive : m.state = .live) (hread : m.readers = 0) (hdef : m.hasDeferredConflict = false) :
    canAccess m [] .take = true := by simp [canAccess, hown, hlive, hread, hdef]

theorem borrowed_cannot_transfer (m : BindingMeta) (path : PlacePath) (cat : TypeCategory)
    (hbor : m.mode = .read_ ∨ m.mode = .edit_) : canAccessWithType m path .take cat = false := by
  rw [canAccessWithType, canAccessByCategory_eq_canAccess]
  rcases hbor with h | h <;> simp [canAccess, h]

theorem let_value_preserved_multi_step {s s' : CowStore} {stmts : List Stmt} {x : BindingId} {m m' : BindingMeta}
    (hwf : CowWF s) (hrun : cowStepMany s stmts = some s') (hmeta : s.meta_ x = some m)
    (hlet : m.perm = .let_) (_hlive : m.state = .live) (hmeta' : s'.meta_ x = some m') (hlive' : m'.state = .live) :
    evalLogical s' x = evalLogical s x := let_preserved_aux hwf hrun hmeta hlet hmeta' hlive'

theorem copy_snapshot_preserved {s s1 s2 : CowStore} {src dst : BindingId} {path : PlacePath} {newVal : LogicalVal}
    (hwf : CowWF s) (hcopy : cowStep s (.cowCopy src dst .var_) = some s1)
    (hwrite : cowStep s1 (.mutateField dst path newVal) = some s2) :
    evalLogical s2 src = evalLogical s src := copy_snapshot_aux hwf hcopy hwrite

theorem cow_refines_eager_copy {s s' : CowStore} {st : Stmt} (hwf : CowWF s) (hstep : cowStep s st = some s') :
    eagerStep (toEager s) st = some (toEager s') := cowStep_refines_eager hwf hstep

theorem disjoint_edits_commute (v v1 v2 : LogicalVal) (p1 p2 : PlacePath) (hdisj : pathsOverlap p1 p2 = false) :
    updatePath (updatePath v p1 v1) p2 v2 = updatePath (updatePath v p2 v2) p1 v1 :=
  updatePath_disjoint_commute v v1 v2 p1 p2 hdisj

theorem edit_exclusive (b : BindingId) (p1 p2 : PlacePath) (op1 op2 : AccessOp)
    (hov : pathsOverlap p1 p2 = true) (hexcl : op1 ≠ .read ∨ op2 ≠ .read) :
    accessConflicts (b, p1, op1) (b, p2, op2) = true ∧ ¬ NoConflicts [(b, p1, op1), (b, p2, op2)] ∧
    ∀ (sig : CallableSig) (m1 m2 : BindingMeta) (f1 f2 : ParamMode),
      sig.paramModes = [f1, f2] → formalToOp f1 = op1 → formalToOp f2 = op2 →
      checkCallArgs sig [⟨b, m1, p1⟩, ⟨b, m2, p2⟩] = false :=
  edit_exclusive_aux b p1 p2 op1 op2 hov hexcl

theorem duplicate_edit_rejected (e : BindingId × PlacePath × AccessOp) (hedit : e.2.2 = .edit)
    (sig : CallableSig) (m : BindingMeta) (hmodes : sig.paramModes = [.edit_, .edit_]) :
    ¬ NoConflicts [e, e] ∧ checkCallArgs sig [⟨e.1, m, e.2.1⟩, ⟨e.1, m, e.2.1⟩] = false := by
  rcases e with ⟨b, p, op⟩; simp only at hedit; subst hedit
  have h := edit_exclusive b p p .edit .edit (pathsOverlap_refl p) (Or.inl (by decide))
  exact ⟨h.2.1, h.2.2 sig m m .edit_ .edit_ hmodes rfl rfl⟩

theorem builtin_mode_coherence (b : BuiltinSig) (u : UserSig) (args : List CallArg)
    (hmodes : b.paramModes = u.paramModes) : checkBuiltinCall b args = checkUserCall u args :=
  checkBuiltinCall_eq_checkUserCall b u args hmodes

theorem pure_excludes_ambient_state (body : Body) (depth : Nat)
    (hchk : checkBody false depth body = true) : usesAmbientOrHw body = false :=
  pure_excludes_ambient_aux body depth hchk

theorem closure_frame {s s' : CowStore} {cl : Closure} {callerId : BindingId}
    (hwf : CowWF s) (hnoEdit : cl.editParams = []) (hfreshCap : ∀ lid ∈ cl.captureLocals, lid ≠ callerId)
    (hbodyLocal : bodyOnlyTargets (fun b => b ≠ callerId ∨ b ∈ cl.editParams) cl.body)
    (hinv : invokeClosure s cl = some s') :
    s'.meta_ callerId = s.meta_ callerId ∧ evalLogical s' callerId = evalLogical s callerId :=
  closure_frame_aux hwf hnoEdit hfreshCap hbodyLocal hinv

theorem fresh_results_distinct {st st1 st2 : ObligState} {p1 p2 : Option ResourceId}
    (h1 : stepOblig st (.produceResult p1) = some st1) (h2 : stepOblig st1 (.produceResult p2) = some st2) :
    st.nextResultId ≠ st1.nextResultId ∧
    (∀ how st3, stepOblig st2 (.handleResult st.nextResultId how) = some st3 →
      ⟨st1.nextResultId, p2⟩ ∈ st3.resultObligs) ∧
    (∀ how st3, stepOblig st2 (.handleResult st1.nextResultId how) = some st3 →
      ⟨st.nextResultId, p1⟩ ∈ st3.resultObligs) :=
  fresh_results_distinct_aux h1 h2

theorem handled_result_on_normal_exit {st st1 stEnd : ObligState} {payload : Option ResourceId}
    {trace : List ObligStep} (hprod : stepOblig st (.produceResult payload) = some st1)
    (hrun : stepObligMany st1 trace = some stEnd) (hexit : stEnd.resultObligs = []) :
    resultDischargedInTrace st.nextResultId trace :=
  handled_result_on_normal_exit_aux hprod hrun hexit

theorem linear_payload_preserved {st st' : ObligState} {rid : ResultId} {r : ResourceId}
    {how : HandleKind} (hwf : ObligWF st) (hmem : ⟨rid, some r⟩ ∈ st.resultObligs)
    (hmust : r ∈ st.mustObligs) (hstep : stepOblig st (.handleResult rid how) = some st') :
    (how ≠ .explicitDiscard ∧ (∀ e ∈ st'.resultObligs, e.id ≠ rid) ∧
      (∀ e ∈ st.resultObligs, e.id ≠ rid → e ∈ st'.resultObligs) ∧ r ∈ st'.mustObligs) ∧
    (stepOblig st (.ignoreResult rid) = none ∧
      ∀ st1, stepOblig st (.consumeMust r) = some st1 → stepOblig st1 (.ignoreResult rid) = none) :=
  ⟨handle_linear_preserves_must_aux hwf hmem hmust hstep, ignore_rejects_linear_aux hwf hmem⟩

theorem normal_exit_conservation {l' : ResourceLedger} {steps : List ResourceStep} {r : ResourceId}
    {loc : ResourceLoc} (hrun : stepResourceMany emptyLedger steps = some l')
    (hexit : NormalExitValid l') (halloc : l'.loc r = some loc) :
    (loc = .consumed ∧ l'.consumeCount r = 1) ∨
    ((loc = .returned ∨ loc = .transferred ∨ ∃ d, loc = .deferred d true) ∧ l'.consumeCount r = 0) :=
  conservation_aux hrun hexit halloc

end SalUniformSemantics
