#ifndef ENCLAVE_T_H__
#define ENCLAVE_T_H__

#include <stdint.h>
#include <wchar.h>
#include <stddef.h>
#include "sgx_edger8r.h" /* for sgx_ocall etc. */


#include <stdlib.h> /* for size_t */

#define SGX_CAST(type, item) ((type)(item))

#ifdef __cplusplus
extern "C" {
#endif

sgx_status_t empty_ecall(int threads);
sgx_status_t AcyclicJoinRun(int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* result, int max_size, int* ret_rows, int* ret_cols);
sgx_status_t AcyclicJoinRunSummary(int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols);
sgx_status_t AcyclicJoinRunProfile(int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t AcyclicJoinRunStageSummary(int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPBaselineRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJCPSeqBaselineRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDBaselineRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);
sgx_status_t POSEJDDSeqBaselineRunStageSummary(int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count);

sgx_status_t SGX_CDECL ocall_print(const char* s);
sgx_status_t SGX_CDECL ocall_now_ms(double* out_ms);
sgx_status_t SGX_CDECL sgx_oc_cpuidex(int cpuinfo[4], int leaf, int subleaf);
sgx_status_t SGX_CDECL sgx_thread_wait_untrusted_event_ocall(int* retval, const void* self);
sgx_status_t SGX_CDECL sgx_thread_set_untrusted_event_ocall(int* retval, const void* waiter);
sgx_status_t SGX_CDECL sgx_thread_setwait_untrusted_events_ocall(int* retval, const void* waiter, const void* self);
sgx_status_t SGX_CDECL sgx_thread_set_multiple_untrusted_events_ocall(int* retval, const void** waiters, size_t total);
sgx_status_t SGX_CDECL pthread_wait_timeout_ocall(int* retval, unsigned long long waiter, unsigned long long timeout);
sgx_status_t SGX_CDECL pthread_create_ocall(int* retval, unsigned long long self);
sgx_status_t SGX_CDECL pthread_wakeup_ocall(int* retval, unsigned long long waiter);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif
