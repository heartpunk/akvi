/*
 * Portions of this file are based on DynamoRIO samples:
 *   api/samples/memval_simple.c
 *   api/samples/utils.c
 * The applicable source notices are reproduced below.
 *
 * Copyright (c) 2017-2021 Google, Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * * Redistributions of source code must retain the above copyright notice,
 *   this list of conditions and the following disclaimer.
 * * Redistributions in binary form must reproduce the above copyright notice,
 *   this list of conditions and the following disclaimer in the documentation
 *   and/or other materials provided with the distribution.
 * * Neither the name of VMware, Inc. nor the names of its contributors may be
 *   used to endorse or promote products derived from this software without
 *   specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL VMWARE, INC. OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 *
 * Copyright (c) 2013-2018 Google, Inc. All rights reserved.
 * Copyright (c) 2011 Massachusetts Institute of Technology. All rights reserved.
 * Copyright (c) 2008 VMware, Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * * Redistributions of source code must retain the above copyright notice,
 *   this list of conditions and the following disclaimer.
 * * Redistributions in binary form must reproduce the above copyright notice,
 *   this list of conditions and the following disclaimer in the documentation
 *   and/or other materials provided with the distribution.
 * * Neither the name of Google, Inc. nor the names of its contributors may be
 *   used to endorse or promote products derived from this software without
 *   specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL GOOGLE, INC. OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH
 * DAMAGE.
 */

/* memval_complete.c
 *
 * Captures memory operations with values (reads and writes).
 * Based on DynamoRIO's memval_simple.c sample.
 */

#include <stddef.h> /* for offsetof */
#include <string.h>
#include "dr_api.h"
#include "drmgr.h"
#include "drutil.h"
#include "drreg.h"
#include "drx.h"

/* Helper macros */
#define BUFFER_SIZE_BYTES(buf) sizeof(buf)
#define BUFFER_SIZE_ELEMENTS(buf) (BUFFER_SIZE_BYTES(buf) / sizeof((buf)[0]))
#define BUFFER_LAST_ELEMENT(buf) (buf)[BUFFER_SIZE_ELEMENTS(buf) - 1]
#define NULL_TERMINATE_BUFFER(buf) BUFFER_LAST_ELEMENT(buf) = 0

#ifdef WINDOWS
#    define IF_WINDOWS(x) x
#    define DIRSEP "\\"
#else
#    define IF_WINDOWS(x) /* nothing */
#    define DIRSEP "/"
#endif

/* We use three buffers:
 * 1. trace_buffer: holds mem_ref_t structs (metadata)
 * 2. write_buffer: holds raw bytes written
 * 3. read_buffer: holds raw bytes read
 */
typedef struct _mem_ref_t {
    ushort size;     /* mem ref size */
    ushort type;     /* instr opcode */
    app_pc addr;     /* mem ref addr */
    app_pc pc;       /* instruction PC */
    bool is_write;   /* true for write, false for read */
} mem_ref_t;

/* Max number of mem_ref a buffer can have. */
#define MAX_NUM_MEM_REFS 4096
/* The maximum size of buffer for holding mem_refs. */
#define MEM_BUF_SIZE (sizeof(mem_ref_t) * MAX_NUM_MEM_REFS)
/* The maximum size of buffer for holding writes/reads. */
#define VAL_BUF_SIZE (MAX_NUM_MEM_REFS * 32)

#define MINSERT instrlist_meta_preinsert

/* Thread-private log file. */
typedef struct {
    file_t log;
    FILE *logf;
} per_thread_t;

/* Cross-instrumentation-phase data. */
typedef struct {
    reg_id_t reg_addr;
    int last_opcode;
    app_pc last_pc;
} instru_data_t;

static client_id_t client_id;
static int tls_idx;
static drx_buf_t *write_buffer;
static drx_buf_t *read_buffer;
static drx_buf_t *trace_buffer;

/* Simple file I/O helpers (adapted from DynamoRIO samples/utils.c) */
static file_t
log_file_open(client_id_t id, void *drcontext, const char *path, const char *name,
              uint flags)
{
    file_t log;
    char buf[MAXIMUM_PATH];
    size_t len;

    /* Use /tmp for log files to avoid permission issues */
    len = dr_snprintf(buf, BUFFER_SIZE_ELEMENTS(buf),
                      "/tmp/%s.%d.log", name, dr_get_thread_id(drcontext));
    DR_ASSERT(len > 0);
    NULL_TERMINATE_BUFFER(buf);
    log = dr_open_file(buf, flags);
    if (log == INVALID_FILE) {
        dr_fprintf(STDERR, "ERROR: Failed to create log file %s\n", buf);
        return INVALID_FILE;
    }
    dr_log(drcontext, DR_LOG_ALL, 1, "Log file %s created\n", buf);
    return log;
}

static FILE *
log_stream_from_file(file_t f)
{
    int fd = (int)(ptr_int_t)f;
    FILE *res = fdopen(fd, "w");
    DR_ASSERT(res != NULL);
    return res;
}

static void
log_stream_close(FILE *f)
{
    fclose(f);
}

/* Requires that hex_buf be at least as long as 2*size + 1. */
static char *
write_hexdump(char *hex_buf, byte *val_base, int size)
{
    int i;
    char *needle = hex_buf;

    for (i = size - 1; i >= 0; --i) {
        needle += dr_snprintf(needle, 2 * size + 1 - (needle - hex_buf), "%02x",
                              val_base[i]);
    }
    return hex_buf;
}

/* Called when the trace buffer has filled up, and needs to be flushed to disk. */
static void
trace_fault(void *drcontext, void *buf_base, size_t size)
{
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);
    mem_ref_t *trace_base = (mem_ref_t *)(char *)buf_base;
    mem_ref_t *trace_ptr = (mem_ref_t *)((char *)buf_base + size);
    byte *write_base = drx_buf_get_buffer_base(drcontext, write_buffer);
    byte *write_ptr = drx_buf_get_buffer_ptr(drcontext, write_buffer);
    byte *read_base = drx_buf_get_buffer_base(drcontext, read_buffer);
    byte *read_ptr = drx_buf_get_buffer_ptr(drcontext, read_buffer);
    int largest_size = 0;
    mem_ref_t *mem_ref;
    char *hex_buf;

    /* find the largest necessary buffer so we only perform a single allocation */
    for (mem_ref = trace_base; mem_ref < trace_ptr; mem_ref++) {
        if (mem_ref->size > largest_size)
            largest_size = mem_ref->size;
    }
    hex_buf = dr_thread_alloc(drcontext, 2 * largest_size + 1);

    /* write the memrefs to disk */
    for (mem_ref = trace_base; mem_ref < trace_ptr; mem_ref++) {
        byte *val_base = mem_ref->is_write ? write_base : read_base;
        const char *op_type = mem_ref->is_write ? "W" : "R";

        fprintf(data->logf, "" PFX " | " PFX ": %s %s %2d %s\n",
                mem_ref->pc, mem_ref->addr, op_type,
                decode_opcode_name(mem_ref->type), mem_ref->size,
                write_hexdump(hex_buf, val_base, mem_ref->size));

        if (mem_ref->is_write) {
            write_base += mem_ref->size;
            DR_ASSERT(write_base <= write_ptr);
        } else {
            read_base += mem_ref->size;
            DR_ASSERT(read_base <= read_ptr);
        }
    }

    dr_thread_free(drcontext, hex_buf, 2 * largest_size + 1);

    /* reset the value buffers (trace buffer gets reset automatically) */
    drx_buf_set_buffer_ptr(drcontext, write_buffer,
                           drx_buf_get_buffer_base(drcontext, write_buffer));
    drx_buf_set_buffer_ptr(drcontext, read_buffer,
                           drx_buf_get_buffer_base(drcontext, read_buffer));
}

/* Instrument a memory READ - capture value BEFORE instruction executes */
static void
instrument_read(void *drcontext, instrlist_t *ilist, instr_t *where,
                int opcode, app_pc pc, instr_t *instr_operands, opnd_t ref)
{
    reg_id_t reg_ptr, reg_tmp, reg_addr;
    ushort type, size;
    bool ok;

    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_tmp) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }
    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_ptr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }
    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_addr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }

    /* Handle register value restoration if needed */
    if (opnd_uses_reg(ref, reg_tmp) &&
        drreg_get_app_value(drcontext, ilist, where, reg_tmp, reg_tmp) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }
    if (opnd_uses_reg(ref, reg_ptr) &&
        drreg_get_app_value(drcontext, ilist, where, reg_ptr, reg_ptr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }
    if (opnd_uses_reg(ref, reg_addr) &&
        drreg_get_app_value(drcontext, ilist, where, reg_addr, reg_addr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }

    /* Get the address being read */
    ok = drutil_insert_get_mem_addr(drcontext, ilist, where, ref, reg_addr, reg_ptr);
    DR_ASSERT(ok);

    /* Save address for value capture */
    MINSERT(ilist, where,
            XINST_CREATE_move(drcontext, opnd_create_reg(reg_tmp),
                              opnd_create_reg(reg_addr)));

    /* Store to trace buffer */
    drx_buf_insert_load_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr);

    /* Store address */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, DR_REG_NULL,
                             opnd_create_reg(reg_addr), OPSZ_PTR,
                             offsetof(mem_ref_t, addr));

    /* Store PC */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_addr,
                             OPND_CREATE_INTPTR((ptr_int_t)pc), OPSZ_PTR,
                             offsetof(mem_ref_t, pc));

    /* Store type (opcode) */
    type = (ushort)opcode;
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_addr,
                             OPND_CREATE_INT16(type), OPSZ_2,
                             offsetof(mem_ref_t, type));

    /* Store size */
    size = (ushort)drutil_opnd_mem_size_in_bytes(ref, instr_operands);
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_addr,
                             OPND_CREATE_INT16(size), OPSZ_2,
                             offsetof(mem_ref_t, size));

    /* Store is_write = false (0) */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_addr,
                             OPND_CREATE_INT8(0), OPSZ_1,
                             offsetof(mem_ref_t, is_write));

    /* Copy the VALUE being read to read_buffer */
    drx_buf_insert_load_buf_ptr(drcontext, read_buffer, ilist, where, reg_ptr);
    drx_buf_insert_buf_memcpy(drcontext, read_buffer, ilist, where, reg_ptr, reg_tmp, size);

    /* Commit trace buffer entry */
    drx_buf_insert_load_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr);
    drx_buf_insert_update_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr,
                                  DR_REG_NULL, sizeof(mem_ref_t));

    if (drreg_unreserve_register(drcontext, ilist, where, reg_addr) != DRREG_SUCCESS)
        DR_ASSERT(false);
    if (drreg_unreserve_register(drcontext, ilist, where, reg_tmp) != DRREG_SUCCESS)
        DR_ASSERT(false);
    if (drreg_unreserve_register(drcontext, ilist, where, reg_ptr) != DRREG_SUCCESS)
        DR_ASSERT(false);
}

/* Instrument a memory WRITE - pre-write phase */
static reg_id_t
instrument_pre_write(void *drcontext, instrlist_t *ilist, instr_t *where, int opcode,
                     app_pc pc, instr_t *instr_operands, opnd_t ref)
{
    reg_id_t reg_ptr, reg_tmp, reg_addr;
    ushort type, size;
    bool ok;

    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_tmp) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return DR_REG_NULL;
    }
    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_ptr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return DR_REG_NULL;
    }

    if (opnd_uses_reg(ref, reg_tmp) &&
        drreg_get_app_value(drcontext, ilist, where, reg_tmp, reg_tmp) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return DR_REG_NULL;
    }
    if (opnd_uses_reg(ref, reg_ptr) &&
        drreg_get_app_value(drcontext, ilist, where, reg_ptr, reg_ptr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return DR_REG_NULL;
    }

    /* Get address */
    ok = drutil_insert_get_mem_addr(drcontext, ilist, where, ref, reg_tmp, reg_ptr);
    DR_ASSERT(ok);
    drx_buf_insert_load_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr);

    /* Store address */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, DR_REG_NULL,
                             opnd_create_reg(reg_tmp), OPSZ_PTR,
                             offsetof(mem_ref_t, addr));

    /* Store PC */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_tmp,
                             OPND_CREATE_INTPTR((ptr_int_t)pc), OPSZ_PTR,
                             offsetof(mem_ref_t, pc));

    if (IF_AARCHXX_ELSE(true, false)) {
        if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_addr) != DRREG_SUCCESS) {
            DR_ASSERT(false);
            return DR_REG_NULL;
        }
        MINSERT(ilist, where,
                XINST_CREATE_move(drcontext, opnd_create_reg(reg_addr),
                                  opnd_create_reg(reg_tmp)));
    }

    /* Store type */
    type = (ushort)opcode;
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_tmp,
                             OPND_CREATE_INT16(type), OPSZ_2, offsetof(mem_ref_t, type));

    /* Store size */
    size = (ushort)drutil_opnd_mem_size_in_bytes(ref, instr_operands);
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_tmp,
                             OPND_CREATE_INT16(size), OPSZ_2, offsetof(mem_ref_t, size));

    /* Store is_write = true (1) */
    drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr, reg_tmp,
                             OPND_CREATE_INT8(1), OPSZ_1, offsetof(mem_ref_t, is_write));

    if (instr_is_call(instr_operands)) {
        app_pc next_pc;
        IF_AARCHXX(DR_ASSERT(false));

        drx_buf_insert_load_buf_ptr(drcontext, write_buffer, ilist, where, reg_ptr);
        next_pc = decode_next_pc(drcontext, instr_get_app_pc(instr_operands));
        drx_buf_insert_buf_store(drcontext, trace_buffer, ilist, where, reg_ptr,
                                 DR_REG_NULL, OPND_CREATE_INTPTR((ptr_int_t)next_pc),
                                 OPSZ_PTR, 0);
        drx_buf_insert_update_buf_ptr(drcontext, write_buffer, ilist, where, reg_ptr,
                                      reg_tmp, sizeof(app_pc));
        if (drreg_unreserve_register(drcontext, ilist, where, reg_tmp) != DRREG_SUCCESS)
            DR_ASSERT(false);
        reg_tmp = DR_REG_NULL;
    } else if (IF_AARCHXX_ELSE(true, false)) {
        MINSERT(ilist, where,
                XINST_CREATE_move(drcontext, opnd_create_reg(reg_tmp),
                                  opnd_create_reg(reg_addr)));
        if (drreg_unreserve_register(drcontext, ilist, where, reg_addr) != DRREG_SUCCESS)
            DR_ASSERT(false);
    }
    if (drreg_unreserve_register(drcontext, ilist, where, reg_ptr) != DRREG_SUCCESS)
        DR_ASSERT(false);
    return reg_tmp;
}

/* Instrument a memory WRITE - post-write phase (capture value AFTER write) */
static void
instrument_post_write(void *drcontext, instrlist_t *ilist, instr_t *where, opnd_t memref,
                      instr_t *write, reg_id_t reg_addr)
{
    reg_id_t reg_ptr;
    ushort stride = (ushort)drutil_opnd_mem_size_in_bytes(memref, write);

    instrlist_set_auto_predicate(ilist, instr_get_predicate(write));

    if (drreg_reserve_register(drcontext, ilist, where, NULL, &reg_ptr) != DRREG_SUCCESS) {
        DR_ASSERT(false);
        return;
    }

    drx_buf_insert_load_buf_ptr(drcontext, write_buffer, ilist, where, reg_ptr);
    drx_buf_insert_buf_memcpy(drcontext, write_buffer, ilist, where, reg_ptr, reg_addr, stride);

    /* Commit trace buffer entry */
    drx_buf_insert_load_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr);
    drx_buf_insert_update_buf_ptr(drcontext, trace_buffer, ilist, where, reg_ptr,
                                  DR_REG_NULL, sizeof(mem_ref_t));

    if (drreg_unreserve_register(drcontext, ilist, where, reg_ptr) != DRREG_SUCCESS)
        DR_ASSERT(false);
    if (drreg_unreserve_register(drcontext, ilist, where, reg_addr) != DRREG_SUCCESS)
        DR_ASSERT(false);

    instrlist_set_auto_predicate(ilist, instr_get_predicate(where));
}

static void
handle_post_write(void *drcontext, instrlist_t *ilist, instr_t *where, reg_id_t reg_addr)
{
    int i;
    instr_t *prev_instr = instr_get_prev_app(where);
    bool seen_memref = false;

    for (i = 0; i < instr_num_dsts(prev_instr); ++i) {
        const opnd_t dst = instr_get_dst(prev_instr, i);
        if (opnd_is_memory_reference(dst)) {
            if (seen_memref) {
                DR_ASSERT_MSG(false, "Found inst with multiple memory destinations");
                break;
            }
            seen_memref = true;
            instrument_post_write(drcontext, ilist, where, dst, prev_instr, reg_addr);
        }
    }
}

static dr_emit_flags_t
event_app_analysis(void *drcontext, void *tag, instrlist_t *bb, bool for_trace,
                   bool translating, void **user_data)
{
    instru_data_t *data = (instru_data_t *)dr_thread_alloc(drcontext, sizeof(*data));
    data->reg_addr = DR_REG_NULL;
    data->last_opcode = OP_INVALID;
    data->last_pc = NULL;
    *user_data = (void *)data;
    return DR_EMIT_DEFAULT;
}

/* For each memory reference app instr, we insert inline code to fill the buffer
 * with instruction entry and memory reference entries.
 */
static dr_emit_flags_t
event_app_instruction(void *drcontext, void *tag, instrlist_t *bb, instr_t *where,
                      bool for_trace, bool translating, void *user_data)
{
    int i;
    instru_data_t *data = (instru_data_t *)user_data;

    /* If the previous instruction was a write, we should handle it. */
    if (data->reg_addr != DR_REG_NULL)
        handle_post_write(drcontext, bb, where, data->reg_addr);
    data->reg_addr = DR_REG_NULL;

    instr_t *instr_fetch = drmgr_orig_app_instr_for_fetch(drcontext);
    if (instr_fetch != NULL) {
        data->last_opcode = instr_get_opcode(instr_fetch);
        data->last_pc = instr_get_app_pc(instr_fetch);
    }

    instr_t *instr_operands = drmgr_orig_app_instr_for_operands(drcontext);
    if (instr_operands == NULL)
        goto event_app_instruction_done;

    DR_ASSERT(instr_is_app(instr_operands));
    DR_ASSERT(data->last_opcode != OP_INVALID);

    /* Handle READS */
    if (instr_reads_memory(instr_operands)) {
        for (i = 0; i < instr_num_srcs(instr_operands); ++i) {
            const opnd_t src = instr_get_src(instr_operands, i);
            if (opnd_is_memory_reference(src)) {
                instrument_read(drcontext, bb, where, data->last_opcode,
                               data->last_pc, instr_operands, src);
            }
        }
    }

    /* Handle WRITES */
    if (instr_writes_memory(instr_operands)) {
        bool seen_memref = false;
        for (i = 0; i < instr_num_dsts(instr_operands); ++i) {
            const opnd_t dst = instr_get_dst(instr_operands, i);
            if (opnd_is_memory_reference(dst)) {
                if (seen_memref) {
                    DR_ASSERT_MSG(false, "Found inst with multiple memory destinations");
                    break;
                }
                data->reg_addr = instrument_pre_write(drcontext, bb, where,
                                                      data->last_opcode, data->last_pc,
                                                      instr_operands, dst);
                seen_memref = true;
            }
        }
    }

event_app_instruction_done:
    if (drmgr_is_last_instr(drcontext, where))
        dr_thread_free(drcontext, data, sizeof(*data));
    return DR_EMIT_DEFAULT;
}

/* We transform string loops into regular loops so we can more easily
 * monitor every memory reference they make.
 */
static dr_emit_flags_t
event_bb_app2app(void *drcontext, void *tag, instrlist_t *bb, bool for_trace,
                 bool translating)
{
    if (!drutil_expand_rep_string(drcontext, bb)) {
        DR_ASSERT(false);
    }
    if (!drx_expand_scatter_gather(drcontext, bb, NULL)) {
        DR_ASSERT(false);
    }
    drx_tail_pad_block(drcontext, bb);
    return DR_EMIT_DEFAULT;
}

static void
event_thread_init(void *drcontext)
{
    per_thread_t *data = dr_thread_alloc(drcontext, sizeof(per_thread_t));
    DR_ASSERT(data != NULL);
    drmgr_set_tls_field(drcontext, tls_idx, data);

    data->log = log_file_open(client_id, drcontext, NULL, "memval_complete",
                              DR_FILE_WRITE_OVERWRITE | DR_FILE_ALLOW_LARGE);
    if (data->log == INVALID_FILE) {
        dr_fprintf(STDERR, "ERROR: Failed to open log file\n");
        return;
    }
    data->logf = log_stream_from_file(data->log);

    /* Write header */
    fprintf(data->logf, "# PC | ADDR: R/W OPCODE SIZE VALUE\n");
}

static void
event_thread_exit(void *drcontext)
{
    per_thread_t *data = drmgr_get_tls_field(drcontext, tls_idx);
    log_stream_close(data->logf);
    dr_thread_free(drcontext, data, sizeof(per_thread_t));
}

static void
event_exit(void)
{
    if (!drmgr_unregister_tls_field(tls_idx) ||
        !drmgr_unregister_thread_init_event(event_thread_init) ||
        !drmgr_unregister_thread_exit_event(event_thread_exit) ||
        !drmgr_unregister_bb_app2app_event(event_bb_app2app) ||
        !drmgr_unregister_bb_insertion_event(event_app_instruction))
        DR_ASSERT(false);

    drx_buf_free(write_buffer);
    drx_buf_free(read_buffer);
    drx_buf_free(trace_buffer);
    drutil_exit();
    drreg_exit();
    drmgr_exit();
    drx_exit();
}

DR_EXPORT void
dr_client_main(client_id_t id, int argc, const char *argv[])
{
    drreg_options_t ops = { sizeof(ops), 4 /*max slots needed*/, false };

    dr_set_client_name("DynamoRIO Client 'memval_complete'",
                       "https://github.com/heartpunk/semantics-inference");
    if (!drmgr_init() || !drutil_init() || !drx_init())
        DR_ASSERT(false);
    if (drreg_init(&ops) != DRREG_SUCCESS)
        DR_ASSERT(false);

    /* register events */
    drmgr_register_exit_event(event_exit);
    if (!drmgr_register_thread_init_event(event_thread_init) ||
        !drmgr_register_thread_exit_event(event_thread_exit) ||
        !drmgr_register_bb_app2app_event(event_bb_app2app, NULL) ||
        !drmgr_register_bb_instrumentation_event(event_app_analysis,
                                                 event_app_instruction, NULL))
        DR_ASSERT(false);
    client_id = id;

    tls_idx = drmgr_register_tls_field();
    trace_buffer = drx_buf_create_trace_buffer(MEM_BUF_SIZE, trace_fault);
    write_buffer = drx_buf_create_circular_buffer(VAL_BUF_SIZE);
    read_buffer = drx_buf_create_circular_buffer(VAL_BUF_SIZE);
    DR_ASSERT(tls_idx != -1 && trace_buffer != NULL &&
              write_buffer != NULL && read_buffer != NULL);

    dr_log(NULL, DR_LOG_ALL, 1, "Client 'memval_complete' initializing\n");
}
