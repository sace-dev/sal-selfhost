-- Core types, lookup/update helpers, and well-formedness invariant for SAL `Memory<item>`.
namespace SalMemoryModel

inductive Origin where
  | heap | foreign
  deriving DecidableEq, Repr

inductive SlotState (Val : Type) where
  | empty | filled (val : Val) | lent (slotId : Nat)
  deriving DecidableEq, Repr

structure MemoryInfo where
  allocationId : Nat
  origin : Origin
  isWhole : Bool
  capacity : Nat
  alignment : Nat
  deriving DecidableEq, Repr

structure MemoryHandle where
  allocationId : Nat
  deriving DecidableEq, Repr

structure EmptySlotHandle where
  allocationId : Nat
  index : Nat
  slotId : Nat
  deriving DecidableEq, Repr

structure Allocation (Val : Type) where
  info : MemoryInfo
  slots : List (SlotState Val)
  deriving DecidableEq

structure HeapState (Val : Type) where
  nextAllocId : Nat
  nextSlotId : Nat
  allocs : List (Allocation Val)
  liveMemories : List MemoryHandle
  liveSlots : List EmptySlotHandle
  deriving DecidableEq

def HeapState.empty (Val : Type) : HeapState Val :=
  { nextAllocId := 0, nextSlotId := 0, allocs := [], liveMemories := [], liveSlots := [] }

inductive Op (Val : Type) where
  | allocate (capacity alignment : Nat) (origin : Origin)
  | read (id index : Nat)
  | write (id index : Nat) (val : Val)
  | take (id index : Nat)
  | move (srcId dstId srcStart dstStart count : Nat)
  | shift (id srcStart dstStart count : Nat)
  | swap (id left right : Nat)
  | slotLend (id index : Nat)
  | slotReturn (slot : EmptySlotHandle) (id : Nat)
  | free (id : Nat)
  | forget (id : Nat)
  deriving DecidableEq

inductive StepResult (Val : Type) where
  | unit | value (v : Val) | memory (handle : MemoryHandle) | emptySlot (handle : EmptySlotHandle)
  deriving DecidableEq

def findAlloc {Val : Type} (allocs : List (Allocation Val)) (id : Nat) : Option (Allocation Val) :=
  allocs.find? (fun a => a.info.allocationId == id)

def replaceAlloc {Val : Type} (allocs : List (Allocation Val)) (id : Nat)
    (updated : Allocation Val) : List (Allocation Val) :=
  allocs.map (fun a => if a.info.allocationId == id then updated else a)

def removeAlloc {Val : Type} (allocs : List (Allocation Val)) (id : Nat) : List (Allocation Val) :=
  allocs.filter (fun a => a.info.allocationId != id)

def removeMem (handles : List MemoryHandle) (id : Nat) : List MemoryHandle :=
  handles.filter (fun m => m.allocationId != id)

def removeSlot (handles : List EmptySlotHandle) (target : EmptySlotHandle) : List EmptySlotHandle :=
  handles.filter (fun s => s != target)

def hasLentSlot {Val : Type} (slots : List (SlotState Val)) : Bool :=
  slots.any (fun s => match s with | .lent _ => true | _ => false)

def slotDroppable {Val : Type} (isPod : Val → Bool) : SlotState Val → Bool
  | .empty => true
  | .filled v => isPod v
  | .lent _ => false

def allDroppable {Val : Type} (isPod : Val → Bool) (slots : List (SlotState Val)) : Bool :=
  slots.all (slotDroppable isPod)

structure HeapWF {Val : Type} (h : HeapState Val) : Prop where
  allocIdsUnique : (h.allocs.map (·.info.allocationId)).Nodup
  allocIdsFresh : ∀ a ∈ h.allocs, a.info.allocationId < h.nextAllocId
  slotLengths : ∀ a ∈ h.allocs, a.slots.length = a.info.capacity
  alignPos : ∀ a ∈ h.allocs, 0 < a.info.alignment
  slotIdsFresh : ∀ a ∈ h.allocs, ∀ sid, SlotState.lent sid ∈ a.slots → sid < h.nextSlotId
  liveMemoriesNodup : h.liveMemories.Nodup
  liveSlotsNodup : h.liveSlots.Nodup
  liveMemoriesValid : ∀ m ∈ h.liveMemories, ∃ a ∈ h.allocs, a.info.allocationId = m.allocationId
  liveSlotsValid : ∀ s ∈ h.liveSlots,
    ∃ a ∈ h.allocs, a.info.allocationId = s.allocationId ∧ a.slots[s.index]? = some (.lent s.slotId)

theorem empty_wf (Val : Type) : HeapWF (HeapState.empty Val) := by
  refine ⟨List.nodup_nil, ?_, ?_, ?_, ?_, List.nodup_nil, List.nodup_nil, ?_, ?_⟩
  all_goals intro x hx; cases hx

end SalMemoryModel
