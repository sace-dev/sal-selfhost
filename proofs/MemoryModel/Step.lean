-- Operational semantics of all 11 core `Memory<item>` operations.
import MemoryModel.RangeOps

namespace SalMemoryModel

def step {Val : Type} (isPod : Val → Bool) (h : HeapState Val) : Op Val → Option (HeapState Val × StepResult Val)
  | .allocate cap align origin =>
    if align == 0 then none
    else
      let id := h.nextAllocId
      let alloc : Allocation Val :=
        { info := { allocationId := id, origin := origin, isWhole := true, capacity := cap, alignment := align }
          slots := List.replicate cap .empty }
      let handle : MemoryHandle := { allocationId := id }
      some ({ h with nextAllocId := id + 1, allocs := alloc :: h.allocs, liveMemories := handle :: h.liveMemories }, .memory handle)
  | .read id idx =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if idx < a.info.capacity then match a.slots[idx]? with | some (.filled v) => some (h, .value v) | _ => none else none
    | none => none
  | .write id idx v =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if idx < a.info.capacity then match a.slots[idx]? with
        | some .empty => some ({ h with allocs := replaceAlloc h.allocs id { a with slots := a.slots.set idx (.filled v) } }, .unit)
        | _ => none else none
    | none => none
  | .take id idx =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if idx < a.info.capacity then match a.slots[idx]? with
        | some (.filled v) => some ({ h with allocs := replaceAlloc h.allocs id { a with slots := a.slots.set idx .empty } }, .value v)
        | _ => none else none
    | none => none
  | .move srcId dstId srcStart dstStart count =>
    if srcId == dstId || !h.liveMemories.contains { allocationId := srcId } || !h.liveMemories.contains { allocationId := dstId } then none
    else match findAlloc h.allocs srcId, findAlloc h.allocs dstId with
    | some srcA, some dstA =>
      if srcStart + count <= srcA.info.capacity && dstStart + count <= dstA.info.capacity then
        match readFilledRange srcA.slots srcStart count with
        | some vals => if rangeAllEmpty dstA.slots dstStart count then
            let allocs1 := replaceAlloc h.allocs srcId { srcA with slots := clearRange srcA.slots srcStart count }
            some ({ h with allocs := replaceAlloc allocs1 dstId { dstA with slots := writeRange dstA.slots dstStart vals } }, .unit)
          else none
        | none => none else none
    | _, _ => none
  | .shift id srcStart dstStart count =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a =>
      if srcStart + count <= a.info.capacity && dstStart + count <= a.info.capacity then
        match readFilledRange a.slots srcStart count with
        | some vals => let cleared := clearRange a.slots srcStart count
          if rangeAllEmpty cleared dstStart count then
            some ({ h with allocs := replaceAlloc h.allocs id { a with slots := writeRange cleared dstStart vals } }, .unit)
          else none
        | none => none else none
    | none => none
  | .swap id left right =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if left < a.info.capacity && right < a.info.capacity then
        match a.slots[left]?, a.slots[right]? with
        | some (.filled vL), some (.filled vR) =>
          some ({ h with allocs := replaceAlloc h.allocs id { a with slots := (a.slots.set left (.filled vR)).set right (.filled vL) } }, .unit)
        | _, _ => none else none
    | none => none
  | .slotLend id idx =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if idx < a.info.capacity then match a.slots[idx]? with
        | some .empty =>
          let sid := h.nextSlotId
          let handle : EmptySlotHandle := { allocationId := id, index := idx, slotId := sid }
          some ({ h with nextSlotId := sid + 1, allocs := replaceAlloc h.allocs id { a with slots := a.slots.set idx (.lent sid) }, liveSlots := handle :: h.liveSlots }, .emptySlot handle)
        | _ => none else none
    | none => none
  | .slotReturn slot id =>
    if slot.allocationId != id || !h.liveMemories.contains { allocationId := id } || !h.liveSlots.contains slot then none
    else match findAlloc h.allocs id with
    | some a => if slot.index < a.info.capacity then match a.slots[slot.index]? with
        | some (.lent sid) => if sid == slot.slotId then
            some ({ h with allocs := replaceAlloc h.allocs id { a with slots := a.slots.set slot.index .empty }, liveSlots := removeSlot h.liveSlots slot }, .unit)
          else none
        | _ => none else none
    | none => none
  | .free id =>
    if !h.liveMemories.contains { allocationId := id } then none
    else match findAlloc h.allocs id with
    | some a => if a.info.origin != .heap || !a.info.isWhole || hasLentSlot a.slots || !allDroppable isPod a.slots then none
        else some ({ h with allocs := removeAlloc h.allocs id, liveMemories := removeMem h.liveMemories id }, .unit)
    | none => none
  | .forget id =>
    if !h.liveMemories.contains { allocationId := id } then none
    else some ({ h with liveMemories := removeMem h.liveMemories id }, .unit)

def stepMany {Val : Type} (isPod : Val → Bool) : HeapState Val → List (Op Val) → Option (HeapState Val)
  | h, [] => some h
  | h, op :: rest => match step isPod h op with | none => none | some (h', _) => stepMany isPod h' rest

end SalMemoryModel
