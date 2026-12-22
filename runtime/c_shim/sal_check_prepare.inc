extern int64_t CHECK_ENTRY(nativeOrderHeaders)(NativeHeaders *);
extern _Bool CHECK_ENTRY(nativePrepareOrdered)(NativeHeaders *, NativeStream *);

static const void *header_data(const CheckFile *file) {
    return (const void *)(intptr_t)sal_rt_own_data(file->header);
}

static void drop_headers(CheckBatch *batch) {
    for (size_t index = 0; index < batch->count; ++index) {
        nativeTextDrop(batch->files[index].header);
        batch->files[index].header = 0;
    }
}

#ifndef SAL_RT_CHECKED_SLOTS
// Checked handles cannot move between threads, so there one thread prepares.
extern _Bool CHECK_ENTRY(nativeHasUses)(NativePlan *);
extern _Bool CHECK_ENTRY(nativeSettled)(int64_t, NativeParts *);
extern void CHECK_ENTRY(nativeOpenHeaders)(NativePlan *);
extern void CHECK_ENTRY(nativeNameHeaders)(NativePlan *);
extern int64_t CHECK_ENTRY(nativeResolveHeader)(NativePlan *, const void *);
extern void CHECK_ENTRY(nativeStackHeader)(NativeHeaders *, const void *);
extern void CHECK_ENTRY(nativeFunctionPart)(int64_t, NativeParts *);
extern void CHECK_ENTRY(nativeTypePart)(int64_t, NativeParts *);
extern void CHECK_ENTRY(nativeVariantPart)(int64_t, NativeParts *);
extern _Bool CHECK_ENTRY(nativeJoinParts)(NativePlan *, NativeParts *, NativeStream *);

// The import index and the type names both read only the parsed headers.
static void name_task(CheckBatch *batch, size_t index, int64_t *layout) {
    (void)layout;
    NativePlan local = {.modules = batch->plan.modules};
    if (index) {
        CHECK_ENTRY(nativeNameHeaders)(&local);
        batch->plan.names = local.names;
    } else {
        CHECK_ENTRY(nativeOpenHeaders)(&local);
        batch->plan.imports = local.imports;
    }
}

static void resolve_task(CheckBatch *batch, size_t index, int64_t *layout) {
    (void)layout;
    NativePlan local = batch->plan;
    CheckFile *file = batch->dispatch[index];
    file->header = CHECK_ENTRY(nativeResolveHeader)(&local, header_data(file));
}

static void part_task(CheckBatch *batch, size_t index, int64_t *layout) {
    (void)layout;
    static void (*const collect[])(int64_t, NativeParts *) = {
        CHECK_ENTRY(nativeFunctionPart), CHECK_ENTRY(nativeTypePart), CHECK_ENTRY(nativeVariantPart)};
    int64_t modules = batch->plan.modules;
    NativeParts parts = {0};
    collect[index](modules, &parts);
    if (index == 1 && !batch->settled) batch->settled = CHECK_ENTRY(nativeSettled)(modules, &parts);
    batch->parts.trees[index] = parts.trees[index];
    batch->parts.indexes[index] = parts.indexes[index];
}

// Restore the module order after workers finish in any order.
static int stack_headers(CheckBatch *batch) {
    NativeHeaders resolved = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&resolved);
    for (size_t index = batch->count; index--;) {
        int64_t position = sal_rt_list_get(batch->order, (int64_t)index);
        if (position < 0 || (uint64_t)position >= batch->count) return 0;
        CHECK_ENTRY(nativeStackHeader)(&resolved, header_data(&batch->files[position]));
    }
    batch->plan.modules = resolved.modules;
    return !resolved.parse_only && !sal_rt_has_arith_error();
}

// Any duplicate or header error sends the command to the diagnostic path.
static int prepare_parallel(CheckBatch *batch) {
    const CheckPhase names = {name_task, 2, 1, 1}, parts = {part_task, 3, 1, 1};
    const CheckPhase resolve = {resolve_task, batch->count, 1, 1};
    if (!CHECK_ENTRY(nativeHasUses)(&batch->plan) && !run_phase(batch, parts)) return 0;
    if (!batch->settled) {
        if (!run_phase(batch, names) || !run_phase(batch, resolve) || !stack_headers(batch)) return 0;
        batch->settled = 1;
        if (!run_phase(batch, parts)) return 0;
    }
    return CHECK_ENTRY(nativeJoinParts)(&batch->plan, &batch->parts, &batch->stream);
}
#endif

static int prepare_stream(CheckBatch *batch) {
    NativeHeaders headers = {0};
    CHECK_ENTRY(nativeEmptyHeaders)(&headers);
    for (size_t index = 0; index < batch->count; ++index) {
        CheckFile *file = &batch->files[index];
        // Path handles belong to the CLI thread. Copy the bytes instead.
        CHECK_ENTRY(nativeCollectHeader)(&headers, header_data(file), text(file->name, file->length));
    }
    batch->order = CHECK_ENTRY(nativeOrderHeaders)(&headers);
    nativeTextDrop(headers.nodes);
    if (sal_rt_has_arith_error() || sal_rt_list_len(batch->order) != (int64_t)batch->count) return 0;
    batch->plan.modules = headers.modules;
#ifndef SAL_RT_CHECKED_SLOTS
    if (batch->workers > 1) return prepare_parallel(batch) && !sal_rt_has_arith_error();
#endif
    drop_headers(batch);
    int success = CHECK_ENTRY(nativePrepareOrdered)(&headers, &batch->stream);
    nativeTextDrop(headers.modules);
    return success && !sal_rt_has_arith_error();
}
