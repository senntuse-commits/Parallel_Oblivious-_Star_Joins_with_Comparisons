#ifndef ENCLAVE_U_H__
#define ENCLAVE_U_H__

#include <stdint.h>
#include <wchar.h>
#include <stddef.h>
#include <string.h>
#include "sgx_edger8r.h" /* for sgx_status_t etc. */


#include <stdlib.h> /* for size_t */

#define SGX_CAST(type, item) ((type)(item))

#ifdef __cplusplus
extern "C" {
#endif

#ifndef OCALL_PRINT_DEFINED__
#define OCALL_PRINT_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_print, (const char* s));
#endif
#ifndef OCALL_NOW_MS_DEFINED__
#define OCALL_NOW_MS_DEFINED__
void SGX_UBRIDGE(SGX_NOCONVENTION, ocall_now_ms, (double* out_ms));
#endif
#ifndef SGX_OC_CPUIDEX_DEFINED__
#define SGX_OC_CPUIDEX_DEFINED__
void SGX_UBRIDGE(SGX_CDECL, sgx_oc_cpuidex, (int cpuinfo[4], int leaf, int subleaf));
#endif
#ifndef SGX_THREAD_WAIT_UNTRUSTED_EVENT_OCALL_DEFINED__
#define SGX_THREAD_WAIT_UNTRUSTED_EVENT_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_wait_untrusted_event_ocall, (const void* self));
#endif
#ifndef SGX_THREAD_SET_UNTRUSTED_EVENT_OCALL_DEFINED__
#define SGX_THREAD_SET_UNTRUSTED_EVENT_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_set_untrusted_event_ocall, (const void* waiter));
#endif
#ifndef SGX_THREAD_SETWAIT_UNTRUSTED_EVENTS_OCALL_DEFINED__
#define SGX_THREAD_SETWAIT_UNTRUSTED_EVENTS_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_setwait_untrusted_events_ocall, (const void* waiter, const void* self));
#endif
#ifndef SGX_THREAD_SET_MULTIPLE_UNTRUSTED_EVENTS_OCALL_DEFINED__
#define SGX_THREAD_SET_MULTIPLE_UNTRUSTED_EVENTS_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, sgx_thread_set_multiple_untrusted_events_ocall, (const void** waiters, size_t total));
#endif
#ifndef PTHREAD_WAIT_TIMEOUT_OCALL_DEFINED__
#define PTHREAD_WAIT_TIMEOUT_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, pthread_wait_timeout_ocall, (unsigned long long waiter, unsigned long long timeout));
#endif
#ifndef PTHREAD_CREATE_OCALL_DEFINED__
#define PTHREAD_CREATE_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, pthread_create_ocall, (unsigned long long self));
#endif
#ifndef PTHREAD_WAKEUP_OCALL_DEFINED__
#define PTHREAD_WAKEUP_OCALL_DEFINED__
int SGX_UBRIDGE(SGX_CDECL, pthread_wakeup_ocall, (unsigned long long waiter));
#endif

sgx_status_t empty_ecall(sgx_enclave_id_t eid, sgx_status_t* retval, int threads);
sgx_status_t AcyclicJoinRun(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* result, int max_size, int* ret_rows, int* ret_cols);
sgx_status_t AcyclicJoinRunSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols);
sgx_status_t AcyclicJoinRunProfile(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t AcyclicJoinRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPSeqBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDSeqBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
