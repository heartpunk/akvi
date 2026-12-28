/* exhaustive_trace.c - Complete execution tracer using CLEAN CALLS
 *
 * Fixed crash at 1250 instructions by using clean calls instead of instruction buffers.
 * Captures:
 * 1. Instructions (PC + disassembly with operands) - via clean call
 * 2. Register values (all GPRs + flags + PC) - via dr_get_mcontext
 * 3. Memory reads with values - via clean call with dr_safe_read
 * 4. Memory writes with values - via clean call with dr_safe_read
 *
 * Slower than buffering but RELIABLE - traces millions of instructions.
 */

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "dr_api.h"
#include "drmgr.h"
#include "drutil.h"
#include "drreg.h"
#include "drx.h"

/* Instruction trace entry */
typedef struct _instr_trace_t {
    app_pc pc;
    ushort opcode;
    ushort flags;  /* HAS_READ | HAS_WRITE */
} instr_trace_t;

/* Memory reference metadata (no values yet) */
typedef struct _mem_ref_t {
    ushort size;
    ushort is_write;  /* 1 for write, 0 for read */
    app_pc addr;
} mem_ref_t;

#define HAS_READ  0x01
#define HAS_WRITE 0x02

/* Thread-private data */
typedef struct {
    FILE *logf;
    bool window_active;
    uint64 instr_count;
    /* For write instrumentation: store address between pre/post calls */
    app_pc pending_write_addr;
    ushort pending_write_size;
    bool has_pending_write;
} per_thread_t;

/* Cross-instrumentation-phase data */
typedef struct {
    reg_id_t reg_addr;
    ushort size;
} instru_data_t;

static client_id_t client_id;
static int tls_idx;
static ptr_uint_t capture_lo = 0, capture_hi = ~(ptr_uint_t)0;
static ptr_uint_t window_begin = 0, window_end = 0;
static int verbosity = 0;  /* 0=silent, 1=errors, 2=info, 3=debug, 4=trace */
static char output_path[MAXIMUM_PATH] = "";  /* Empty = use default /tmp path */

/* NO BUFFERS - using clean calls only */

/* Logging macros with verbosity levels */
#define LOG_ERROR(fmt, ...) do { if (verbosity >= 1) dr_fprintf(STDERR, "[ERROR] " fmt "\n", ##__VA_ARGS__); } while(0)
#define LOG_INFO(fmt, ...)  do { if (verbosity >= 2) dr_fprintf(STDERR, "[INFO]  " fmt "\n", ##__VA_ARGS__); } while(0)
#define LOG_DEBUG(fmt, ...) do { if (verbosity >= 3) dr_fprintf(STDERR, "[DEBUG] " fmt "\n", ##__VA_ARGS__); } while(0)
#define LOG_TRACE(fmt, ...) do { if (verbosity >= 4) dr_fprintf(STDERR, "[TRACE] " fmt "\n", ##__VA_ARGS__); } while(0)

/* Helper to write hex dump of value */
static void
write_hexdump(FILE *f, byte *val_base, int size)
{
    /* Print in little-endian byte order (LSB first) */
    for (int i = size - 1; i >= 0; --i) {
        fprintf(f, "%02x", val_base[i]);
    }
}

/* UNUSED: Safe read for ALL addresses - writes sentinel 0xff on failure.
 * Handles invalid addresses (null pointers, unmapped memory, etc.)
 * Not needed when tracing simple generated C code (no invalid accesses).
static void
safe_read_to_buffer(app_pc addr, void *buf_ptr, size_t size)
{
    size_t bytes_read = 0;
    if (!dr_safe_read(addr, size, buf_ptr, &bytes_read) || bytes_read < size) {
        memset(buf_ptr, 0xff, size);
    }
}
*/

/* Clean call: Log instruction with register state
 * This is called for EVERY instruction.
 * Much slower than buffering, but avoids the crash at 1250 instructions.
 * Memory operations are logged separately via clean calls.
 */
static void
log_instruction(app_pc pc)
{
    void *drcontext = dr_get_current_drcontext();
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);

    if (window_begin) {
        if ((ptr_uint_t)pc == window_begin) data->window_active = true;
        if ((ptr_uint_t)pc == window_end) data->window_active = false;
        if (!data->window_active) return;
    }
    LOG_TRACE("log_instruction: pc=0x%016lx", (unsigned long)pc);

    data->instr_count++;

    /* Decode instruction to get opcode name */
    instr_t instr;
    instr_init(drcontext, &instr);
    app_pc next_pc = decode(drcontext, pc, &instr);

    if (next_pc == NULL) {
        LOG_ERROR("Failed to decode instruction at 0x%016lx", (unsigned long)pc);
        fprintf(data->logf, "0x%016lx: <decode failed>\n", (unsigned long)pc);
        instr_free(drcontext, &instr);
        return;
    }

    /* Print instruction with operands using disassembly */
    char disasm_buf[256];
    instr_disassemble_to_buffer(drcontext, &instr, disasm_buf, sizeof(disasm_buf));
    fprintf(data->logf, "0x%016lx: %s\n", (unsigned long)pc, disasm_buf);

    /* Get machine context to read register values */
    dr_mcontext_t mc;
    mc.size = sizeof(mc);
    mc.flags = DR_MC_CONTROL | DR_MC_INTEGER;  /* Get GPRs and PC, skip FP/SIMD for performance */
    dr_get_mcontext(drcontext, &mc);

    /* Log all general-purpose register values (in consistent order) */
    /* Based on dr_mcxtx.h order for x86_64: rdi, rsi, rbp, rsp, rbx, rdx, rcx, rax, r8-r15 */
#ifdef X64
    fprintf(data->logf, "  REGS: rax=0x%016lx rbx=0x%016lx rcx=0x%016lx rdx=0x%016lx\n",
            (unsigned long)mc.rax, (unsigned long)mc.rbx,
            (unsigned long)mc.rcx, (unsigned long)mc.rdx);
    fprintf(data->logf, "        rsi=0x%016lx rdi=0x%016lx rbp=0x%016lx rsp=0x%016lx\n",
            (unsigned long)mc.rsi, (unsigned long)mc.rdi,
            (unsigned long)mc.rbp, (unsigned long)mc.rsp);
    fprintf(data->logf, "        r8=0x%016lx  r9=0x%016lx  r10=0x%016lx r11=0x%016lx\n",
            (unsigned long)mc.r8,  (unsigned long)mc.r9,
            (unsigned long)mc.r10, (unsigned long)mc.r11);
    fprintf(data->logf, "        r12=0x%016lx r13=0x%016lx r14=0x%016lx r15=0x%016lx\n",
            (unsigned long)mc.r12, (unsigned long)mc.r13,
            (unsigned long)mc.r14, (unsigned long)mc.r15);
    fprintf(data->logf, "        rflags=0x%016lx rip=0x%016lx\n",
            (unsigned long)mc.rflags, (unsigned long)mc.rip);
#else /* 32-bit x86 */
    fprintf(data->logf, "  REGS: eax=0x%08x ebx=0x%08x ecx=0x%08x edx=0x%08x\n",
            (unsigned int)mc.eax, (unsigned int)mc.ebx,
            (unsigned int)mc.ecx, (unsigned int)mc.edx);
    fprintf(data->logf, "        esi=0x%08x edi=0x%08x ebp=0x%08x esp=0x%08x\n",
            (unsigned int)mc.esi, (unsigned int)mc.edi,
            (unsigned int)mc.ebp, (unsigned int)mc.esp);
    fprintf(data->logf, "        eflags=0x%08x eip=0x%08x\n",
            (unsigned int)mc.eflags, (unsigned int)mc.eip);
#endif

    /* Flush periodically to avoid losing data on crash (like fulltrace does) */
    if (data->instr_count % 1000 == 0) {
        LOG_DEBUG("Flushed at instruction %llu", (unsigned long long)data->instr_count);
        fflush(data->logf);
    }

    instr_free(drcontext, &instr);
}

/* Clean call: Log memory READ with value */
static void
log_mem_read(app_pc addr, size_t size)
{
    void *drcontext = dr_get_current_drcontext();
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);
    byte *value = NULL;
    size_t bytes_read = 0;
    bool allocated = false;

    LOG_TRACE("log_mem_read: addr=0x%016lx size=%zu", (unsigned long)addr, size);

    /* Allocate buffer dynamically for large operations */
    byte stack_buf[256];
    if (size <= 256) {
        value = stack_buf;
    } else {
        value = (byte *)dr_global_alloc(size);
        allocated = true;
        LOG_DEBUG("Allocated %zu bytes for large read", size);
    }

    fprintf(data->logf, "  READ@0x%016lx:%zu:", (unsigned long)addr, size);

    /* Safely read memory value */
    if (dr_safe_read(addr, size, value, &bytes_read) && bytes_read == size) {
        LOG_TRACE("  Read successful: %zu bytes", bytes_read);
        write_hexdump(data->logf, value, (int)size);
    } else {
        LOG_DEBUG("  Read failed at 0x%016lx (bytes_read=%zu)", (unsigned long)addr, bytes_read);
        /* If read fails, print sentinel value */
        for (size_t i = 0; i < size; i++) {
            fprintf(data->logf, "ff");
        }
    }
    fprintf(data->logf, "\n");

    if (allocated) {
        dr_global_free(value, size);
    }
}

/* Clean call: Store write address BEFORE instruction executes */
static void
log_mem_write_pre(app_pc addr, size_t size)
{
    void *drcontext = dr_get_current_drcontext();
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);

    LOG_TRACE("log_mem_write_pre: addr=0x%016lx size=%zu", (unsigned long)addr, size);

    /* Store in TLS for post-write handler (no size limit!) */
    data->pending_write_addr = addr;
    data->pending_write_size = (ushort)size;
    data->has_pending_write = true;
}

/* Clean call: Log write value AFTER instruction executes */
static void
log_mem_write_post(void)
{
    void *drcontext = dr_get_current_drcontext();
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);
    byte *value = NULL;
    size_t bytes_read = 0;
    bool allocated = false;

    if (!data->has_pending_write) {
        LOG_ERROR("log_mem_write_post called without pending write");
        return;
    }

    LOG_TRACE("log_mem_write_post: addr=0x%016lx size=%u",
              (unsigned long)data->pending_write_addr, data->pending_write_size);

    /* Allocate buffer dynamically for large operations */
    byte stack_buf[256];
    if (data->pending_write_size <= 256) {
        value = stack_buf;
    } else {
        value = (byte *)dr_global_alloc(data->pending_write_size);
        allocated = true;
        LOG_DEBUG("Allocated %u bytes for large write", data->pending_write_size);
    }

    fprintf(data->logf, "  WRITE@0x%016lx:%u:",
            (unsigned long)data->pending_write_addr, data->pending_write_size);

    /* Read the written value */
    if (dr_safe_read(data->pending_write_addr, data->pending_write_size,
                     value, &bytes_read) && bytes_read == data->pending_write_size) {
        LOG_TRACE("  Write read successful: %zu bytes", bytes_read);
        write_hexdump(data->logf, value, (int)data->pending_write_size);
    } else {
        LOG_DEBUG("  Write read failed at 0x%016lx (bytes_read=%zu)",
                  (unsigned long)data->pending_write_addr, bytes_read);
        /* If read fails, print sentinel value */
        for (size_t i = 0; i < data->pending_write_size; i++) {
            fprintf(data->logf, "ff");
        }
    }
    fprintf(data->logf, "\n");

    if (allocated) {
        dr_global_free(value, data->pending_write_size);
    }

    data->has_pending_write = false;
}

/* REMOVED: trace_fault - no longer needed without instr_buffer */

/* Instrument every instruction - using CLEAN CALL (like fulltrace.c) */
static void
instrument_instr(void *drcontext, instrlist_t *ilist, instr_t *where,
                 app_pc pc, int opcode, ushort flags)
{
    /* Insert clean call to log_instruction.
     * This is MUCH slower than buffering, but it WORKS (doesn't crash at 1250).
     * fulltrace.c uses this approach successfully for millions of instructions.
     */
    dr_insert_clean_call(drcontext, ilist, where, (void *)log_instruction,
                        false /* no FP save */, 1 /* arg */,
                        OPND_CREATE_INTPTR((ptr_int_t)pc));
}

/* Compute addresses from the application context inside a clean call.
 * Avoid drreg scratch-register spills contaminating later snapshots. */
static void
capture_memory(app_pc pc, bool is_write)
{
    void *ctx = dr_get_current_drcontext();
    per_thread_t *thread = drmgr_get_tls_field(ctx, tls_idx);
    if (window_begin && !thread->window_active) return;
    dr_mcontext_t mc = { .size = sizeof(mc), .flags = DR_MC_CONTROL | DR_MC_INTEGER };
    DR_ASSERT(dr_get_mcontext(ctx, &mc));
    instr_t instr;
    instr_init(ctx, &instr);
    DR_ASSERT(decode(ctx, pc, &instr) != NULL);
    int count = is_write ? instr_num_dsts(&instr) : instr_num_srcs(&instr);
    for (int i = 0; i < count; ++i) {
        opnd_t operand = is_write ? instr_get_dst(&instr, i) : instr_get_src(&instr, i);
        if (!opnd_is_memory_reference(operand)) continue;
        app_pc address = opnd_compute_address(operand, &mc);
        size_t size = drutil_opnd_mem_size_in_bytes(operand, &instr);
        if (is_write) { log_mem_write_pre(address, size); break; }
        else log_mem_read(address, size);
    }
    instr_free(ctx, &instr);
}
static void
instrument_read(void *ctx, instrlist_t *ilist, instr_t *where,
                instr_t *instr_operands, opnd_t ref)
{
    dr_insert_clean_call(ctx, ilist, where, (void *)capture_memory, false, 2,
        OPND_CREATE_INTPTR((ptr_int_t)instr_get_app_pc(instr_operands)), OPND_CREATE_INT32(0));
}
static void
instrument_write(void *ctx, instrlist_t *ilist, instr_t *where,
                 instr_t *instr_operands, opnd_t ref)
{
    dr_insert_clean_call(ctx, ilist, where, (void *)capture_memory, false, 2,
        OPND_CREATE_INTPTR((ptr_int_t)instr_get_app_pc(instr_operands)), OPND_CREATE_INT32(1));
    instr_t *after = INSTR_CREATE_label(ctx);
    instrlist_meta_postinsert(ilist, where, after);
    dr_insert_clean_call(ctx, ilist, after, (void *)log_mem_write_post, false, 0);
}

static dr_emit_flags_t
event_app_analysis(void *drcontext, void *tag, instrlist_t *bb, bool for_trace,
                   bool translating, void **user_data)
{
    instru_data_t *data = (instru_data_t *)dr_thread_alloc(drcontext, sizeof(*data));
    data->reg_addr = DR_REG_NULL;
    data->size = 0;
    *user_data = (void *)data;
    return DR_EMIT_DEFAULT;
}

static dr_emit_flags_t
event_app_instruction(void *drcontext, void *tag, instrlist_t *bb, instr_t *where,
                      bool for_trace, bool translating, void *user_data)
{
    instru_data_t *data = (instru_data_t *)user_data;

    instr_t *instr_fetch = drmgr_orig_app_instr_for_fetch(drcontext);
    if (instr_fetch == NULL)
        goto done;

    app_pc pc = instr_get_app_pc(instr_fetch);
    if ((ptr_uint_t)pc < capture_lo || (ptr_uint_t)pc >= capture_hi)
        goto done;
    int opcode = instr_get_opcode(instr_fetch);
    instr_t *instr_operands = drmgr_orig_app_instr_for_operands(drcontext);

    if (instr_operands == NULL || !instr_is_app(instr_operands))
        goto done;

    ushort flags = 0;
    bool has_read = instr_reads_memory(instr_operands);
    bool has_write = instr_writes_memory(instr_operands);

    if (has_read) flags |= HAS_READ;
    if (has_write) flags |= HAS_WRITE;

    /* Instrument the instruction itself (ALWAYS) */
    instrument_instr(drcontext, bb, where, pc, opcode, flags);

    /* Instrument reads */
    if (has_read) {
        for (int i = 0; i < instr_num_srcs(instr_operands); ++i) {
            const opnd_t src = instr_get_src(instr_operands, i);
            if (opnd_is_memory_reference(src)) {
                instrument_read(drcontext, bb, where, instr_operands, src);
            }
        }
    }

    /* Instrument writes (uses TLS, no register preservation needed) */
    if (has_write) {
        for (int i = 0; i < instr_num_dsts(instr_operands); ++i) {
            const opnd_t dst = instr_get_dst(instr_operands, i);
            if (opnd_is_memory_reference(dst)) {
                instrument_write(drcontext, bb, where, instr_operands, dst);
                break;  /* Handle only first write */
            }
        }
    }

done:
    if (drmgr_is_last_instr(drcontext, where))
        dr_thread_free(drcontext, data, sizeof(*data));
    return DR_EMIT_DEFAULT;
}

static void
event_thread_init(void *drcontext)
{
    char buf[MAXIMUM_PATH];
    file_t log;
    per_thread_t *data = dr_thread_alloc(drcontext, sizeof(per_thread_t));
    DR_ASSERT(data != NULL);
    drmgr_set_tls_field(drcontext, tls_idx, data);

    /* Use custom output path if provided, otherwise default to /tmp */
    if (output_path[0] != '\0') {
        dr_snprintf(buf, sizeof(buf), "%s", output_path);
    } else {
        dr_snprintf(buf, sizeof(buf), "/tmp/exhaustive_trace.%d.%d.log", dr_get_process_id(), dr_get_thread_id(drcontext));
    }
    log = dr_open_file(buf, DR_FILE_WRITE_OVERWRITE | DR_FILE_ALLOW_LARGE);
    if (log == INVALID_FILE) {
        dr_fprintf(STDERR, "ERROR: Failed to create log file %s\n", buf);
        return;
    }
    data->logf = fdopen((int)(ptr_int_t)log, "w");
    DR_ASSERT(data->logf != NULL);
    data->instr_count = 0;
    data->window_active = false;
    data->pending_write_addr = NULL;
    data->pending_write_size = 0;
    data->has_pending_write = false;

    fprintf(data->logf, "# Exhaustive Trace: Instructions + Registers + Memory\n");
}

static void
event_thread_exit(void *drcontext)
{
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);
    fflush(data->logf);
    dr_fprintf(STDERR, "[ExhaustiveTrace] Instruction count: %llu\n",
               (unsigned long long)data->instr_count);
    fclose(data->logf);
    dr_thread_free(drcontext, data, sizeof(per_thread_t));
}

static void
event_exit(void)
{
    if (!drmgr_unregister_tls_field(tls_idx) ||
        !drmgr_unregister_thread_init_event(event_thread_init) ||
        !drmgr_unregister_thread_exit_event(event_thread_exit) ||
        !drmgr_unregister_bb_insertion_event(event_app_instruction))
        DR_ASSERT(false);

    /* NO buffers - using clean calls only */
    drutil_exit();
    drreg_exit();
    drmgr_exit();
    drx_exit();
}

DR_EXPORT void
dr_client_main(client_id_t id, int argc, const char *argv[])
{
    drreg_options_t ops = {
        .struct_size = sizeof(ops),
        .num_spill_slots = 8,  /* Increased for clean calls + drx_buf operations */
        .conservative = false,
    };

    const char *begin = getenv("TM_WINDOW_BEGIN"), *end = getenv("TM_WINDOW_END");
    if (begin) window_begin = strtoull(begin, NULL, 0);
    if (end) window_end = strtoull(end, NULL, 0);
    const char *lo = getenv("TM_TRACE_LO"), *hi = getenv("TM_TRACE_HI");
    if (lo) capture_lo = strtoull(lo, NULL, 0);
    if (hi) capture_hi = strtoull(hi, NULL, 0);

    /* Parse verbosity from environment variable EXHAUSTIVE_TRACE_VERBOSE (FIRST!) */
    const char *verbose_env = getenv("EXHAUSTIVE_TRACE_VERBOSE");
    if (verbose_env != NULL) {
        verbosity = atoi(verbose_env);
        if (verbosity < 0) verbosity = 0;
        if (verbosity > 4) verbosity = 4;
    }

    /* Parse command-line arguments: -o <output_path>
     *
     * DynamoRIO passes -c_args as:
     *   argv[1] = "-c_args"
     *   argv[2] = "-o /path/to/file" (entire string)
     *
     * We need to parse argv[2] by splitting on whitespace.
     */
    for (int i = 1; i < argc; i++) {
        /* Check if this is "-c_args" - the next arg contains our options */
        if (strcmp(argv[i], "-c_args") == 0 && i + 1 < argc) {
            const char *args_str = argv[i + 1];

            /* Parse "-o /path" from the string */
            const char *o_flag = strstr(args_str, "-o ");
            if (o_flag != NULL) {
                /* Skip "-o " (3 characters) */
                const char *path_start = o_flag + 3;
                /* Copy until end of string or whitespace */
                int j = 0;
                while (path_start[j] != '\0' && path_start[j] != ' ' && j < MAXIMUM_PATH - 1) {
                    output_path[j] = path_start[j];
                    j++;
                }
                output_path[j] = '\0';
            }
            i++;  /* Skip the args string */
        }
        /* Also handle traditional separate arguments (for backwards compatibility) */
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            dr_snprintf(output_path, sizeof(output_path), "%s", argv[i + 1]);
            i++;  /* Skip next arg (the path) */
        }
    }

    LOG_INFO("exhaustive_trace initializing with verbosity=%d", verbosity);
    LOG_INFO("  Verbosity levels: 0=silent 1=errors 2=info 3=debug 4=trace");
    if (output_path[0] != '\0') {
        LOG_INFO("  Output path: %s", output_path);
    }

    dr_set_client_name("DynamoRIO Client 'exhaustive_trace'",
                       "https://github.com/heartpunk/semantics-inference");

    if (!drmgr_init() || !drutil_init() || !drx_init()) {
        LOG_ERROR("Failed to initialize DynamoRIO managers");
        DR_ASSERT(false);
    }
    if (drreg_init(&ops) != DRREG_SUCCESS) {
        LOG_ERROR("Failed to initialize drreg");
        DR_ASSERT(false);
    }

    LOG_DEBUG("Registering event handlers");
    drmgr_register_exit_event(event_exit);
    if (!drmgr_register_thread_init_event(event_thread_init) ||
        !drmgr_register_thread_exit_event(event_thread_exit) ||
        !drmgr_register_bb_instrumentation_event(event_app_analysis,
                                                 event_app_instruction, NULL)) {
        LOG_ERROR("Failed to register event handlers");
        DR_ASSERT(false);
    }

    client_id = id;
    tls_idx = drmgr_register_tls_field();
    /* NO buffers - using clean calls only for now */
    if (tls_idx == -1) {
        LOG_ERROR("Failed to register TLS field");
    }
    DR_ASSERT(tls_idx != -1);

    LOG_INFO("Client 'exhaustive_trace' initialized successfully (clean calls mode)");
    dr_log(NULL, DR_LOG_ALL, 1, "Client 'exhaustive_trace' initializing (clean calls)\n");
}
