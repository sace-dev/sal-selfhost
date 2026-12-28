-- Eager-copy reference operational semantics (ground truth for CoW refinement).

import MemoryModel.UniformStore

namespace SalUniformSemantics

def eagerStep (st : EagerStore) : Stmt → Option EagerStore
  | .assign x v =>
      match st x with
      | some (m, _) =>
          if canAccess m [] .write then some (fun b => if b == x then some (m, v) else st b) else none
      | none => none
  | .mutateField x path v =>
      match st x with
      | some (m, cur) =>
          if canAccess m path .write then some (fun b => if b == x then some (m, updatePath cur path v) else st b) else none
      | none => none
  | .cowCopy src dst perm =>
      match st src, st dst with
      | some (m, v), none =>
          if canAccess m [] .read then some (fun b => if b == dst then some (freshOwnedMeta perm, v) else st b) else none
      | _, _ => none
  | .editCall x path f =>
      match st x with
      | some (m, cur) =>
          if canAccess m path .edit then some (fun b => if b == x then some (m, updatePath cur path (f cur)) else st b) else none
      | none => none
  | .takeMove src dst perm =>
      match st src, st dst with
      | some (m, v), none =>
          if canAccess m [] .take then
            some (fun b =>
              if b == dst then some (freshOwnedMeta perm, v)
              else if b == src then some ({ m with state := .moved }, v)
              else st b)
          else none
      | _, _ => none

end SalUniformSemantics
