-- Helper proof bodies for multi-step let preservation, copy snapshot, closure frame, and conservation.

import MemoryModel.UniformCowRefines
import MemoryModel.UniformObligTrace
import MemoryModel.UniformLedgerProofs

namespace SalUniformSemantics

theorem let_preserved_aux
    {s s' : CowStore} {stmts : List Stmt} {x : BindingId} {m m' : BindingMeta}
    (hwf : CowWF s) (hrun : cowStepMany s stmts = some s')
    (hmeta : s.meta_ x = some m) (hlet : m.perm = .let_)
    (hmeta' : s'.meta_ x = some m') (hlive' : m'.state = .live) :
    evalLogical s' x = evalLogical s x := by
  induction stmts generalizing s with
  | nil => cases hrun; rfl
  | cons st rest ih =>
    simp only [cowStepMany] at hrun
    cases hs : cowStep s st with
    | none => rw [hs] at hrun; cases hrun
    | some mid =>
      rw [hs] at hrun
      rcases cowStep_preserves_live_let hwf hs hmeta hlet with ⟨hmMid, hvMid⟩ | ⟨hmMoved, _⟩
      · exact (ih (cowStep_preserves_wf hwf hs) hrun hmMid).trans hvMid
      · have hf := cowStepMany_moved_stays_moved hrun hmMoved rfl
        rw [hmeta'] at hf; cases hf; simp at hlive'

theorem copy_snapshot_aux
    {s s1 s2 : CowStore} {src dst : BindingId} {path : PlacePath} {newVal : LogicalVal}
    (hwf : CowWF s) (hcopy : cowStep s (.cowCopy src dst .var_) = some s1)
    (hwrite : cowStep s1 (.mutateField dst path newVal) = some s2) :
    evalLogical s2 src = evalLogical s src := by
  have hwf1 : CowWF s1 := cowStep_preserves_wf hwf hcopy
  simp only [cowStep] at hcopy
  cases hms : s.meta_ src with | none => simp [hms] at hcopy | some ms =>
  cases hhs : s.handle src with | none => simp [hms, hhs] at hcopy | some hs =>
  cases hmd : s.meta_ dst with | some _ => simp [hms, hhs, hmd] at hcopy | none =>
  have hne : src ≠ dst := by intro heq; subst heq; rw [hms] at hmd; cases hmd
  simp only [hms, hhs, hmd] at hcopy
  split at hcopy
  · cases hcopy
    have hnot : src ∉ stmtTarget (.mutateField dst path newVal) := by simpa [stmtTarget] using hne
    simpa [evalLogical, beq_false_of_ne hne] using (cowStep_preserves_non_target hwf1 hwrite hnot).2
  · cases hcopy

theorem closure_frame_aux {s s' : CowStore} {cl : Closure} {callerId : BindingId}
    (hwf : CowWF s) (hnoEdit : cl.editParams = [])
    (hfreshCap : ∀ lid ∈ cl.captureLocals, lid ≠ callerId)
    (hbodyLocal : bodyOnlyTargets (fun b => b ≠ callerId ∨ b ∈ cl.editParams) cl.body)
    (hinv : invokeClosure s cl = some s') :
    s'.meta_ callerId = s.meta_ callerId ∧ evalLogical s' callerId = evalLogical s callerId := by
  simp only [invokeClosure] at hinv
  cases hcap : installCaptures s (List.zip cl.captureSources cl.captureLocals) with
  | none => rw [hcap] at hinv; cases hinv
  | some s1 =>
    rw [hcap] at hinv
    have hzipNe : ∀ p ∈ List.zip cl.captureSources cl.captureLocals, p.2 ≠ callerId :=
      fun p hp => hfreshCap p.2 (List.of_mem_zip hp).2
    have ⟨hwf1, hm1, hv1⟩ := installCaptures_preserves hwf hzipNe hcap
    have hnotBody : ∀ stmt ∈ cl.body, callerId ∉ stmtTarget stmt := by
      intro stmt hstmt hmem
      have hallow := hbodyLocal stmt hstmt callerId hmem
      rw [hnoEdit] at hallow
      rcases hallow with hne | hnil
      · exact hne rfl
      · cases hnil
    have ⟨hm2, hv2⟩ := cowStepMany_preserves_non_target hwf1 hnotBody hinv
    exact ⟨hm2.trans hm1, hv2.trans hv1⟩

theorem conservation_aux
    {l' : ResourceLedger} {steps : List ResourceStep} {r : ResourceId} {loc : ResourceLoc}
    (hrun : stepResourceMany emptyLedger steps = some l')
    (hexit : NormalExitValid l') (halloc : l'.loc r = some loc) :
    (loc = .consumed ∧ l'.consumeCount r = 1) ∨
    ((loc = .returned ∨ loc = .transferred ∨ ∃ d, loc = .deferred d true) ∧ l'.consumeCount r = 0) := by
  have hwf := stepResourceMany_preserves_wf emptyLedger_wf hrun
  have hcons := hexit r loc halloc
  cases loc with
  | consumed => left; exact ⟨rfl, (hwf r).2.1 halloc⟩
  | returned => right; exact ⟨Or.inl rfl, (hwf r).2.2 .returned halloc (by decide)⟩
  | transferred => right; exact ⟨Or.inr (Or.inl rfl), (hwf r).2.2 .transferred halloc (by decide)⟩
  | deferred d uncond =>
    cases uncond with
    | false => simp [isConservedLoc] at hcons
    | true => right; exact ⟨Or.inr (Or.inr ⟨d, rfl⟩), (hwf r).2.2 (.deferred d true) halloc (by intro h; cases h)⟩
  | localVar _ | preTryTemp _ | closureEnv _ => simp [isConservedLoc] at hcons


theorem pure_excludes_ambient_aux (body : Body) (depth : Nat)
    (hchk : checkBody false depth body = true) : usesAmbientOrHw body = false := by
  induction body generalizing depth with
  | pureOp => rfl
  | readGlobal _ | writeGlobal _ | readTls _ | writeTls _ | callHw _ => simp [checkBody] at hchk
  | unsafeBlock inner ih => exact ih (depth + 1) hchk
  | seq a b iha ihb | branch a b iha ihb =>
    simp only [checkBody, Bool.and_eq_true] at hchk
    simp [usesAmbientOrHw, iha depth hchk.1, ihb depth hchk.2]

end SalUniformSemantics
