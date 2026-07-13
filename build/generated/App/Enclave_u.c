#include "Enclave_u.h"
#include <errno.h>

typedef struct ms_empty_ecall_t {
	sgx_status_t ms_retval;
	int ms_threads;
} ms_empty_ecall_t;

typedef struct ms_AcyclicJoinRun_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int ms_mode;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int* ms_parent;
	int ms_root;
	int* ms_join_col_parent;
	int* ms_join_col_child;
	int* ms_table_keys;
	int ms_tau_or_out_size;
	int ms_materialize_padding;
	double ms_do_epsilon;
	double ms_do_delta;
	int* ms_result;
	int ms_max_size;
	int* ms_ret_rows;
	int* ms_ret_cols;
} ms_AcyclicJoinRun_t;

typedef struct ms_AcyclicJoinRunSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int ms_mode;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int* ms_parent;
	int ms_root;
	int* ms_join_col_parent;
	int* ms_join_col_child;
	int* ms_table_keys;
	int ms_tau_or_out_size;
	int ms_materialize_padding;
	double ms_do_epsilon;
	double ms_do_delta;
	int* ms_ret_rows;
	int* ms_ret_cols;
} ms_AcyclicJoinRunSummary_t;

typedef struct ms_AcyclicJoinRunProfile_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int ms_mode;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int* ms_parent;
	int ms_root;
	int* ms_join_col_parent;
	int* ms_join_col_child;
	int* ms_table_keys;
	int ms_tau_or_out_size;
	int ms_materialize_padding;
	double ms_do_epsilon;
	double ms_do_delta;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_AcyclicJoinRunProfile_t;

typedef struct ms_AcyclicJoinRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int ms_mode;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int* ms_parent;
	int ms_root;
	int* ms_join_col_parent;
	int* ms_join_col_child;
	int* ms_table_keys;
	int ms_tau_or_out_size;
	int ms_materialize_padding;
	double ms_do_epsilon;
	double ms_do_delta;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_AcyclicJoinRunStageSummary_t;

typedef struct ms_POSEJCPRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int* ms_branch_child;
	int* ms_branch_center_key_col;
	int* ms_branch_child_key_col;
	int* ms_branch_center_value_col;
	int* ms_branch_child_value_col;
	int* ms_branch_comparison;
	int ms_branch_count;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJCPRunStageSummary_t;

typedef struct ms_POSEJCPBaselineRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int* ms_branch_child;
	int* ms_branch_center_key_col;
	int* ms_branch_child_key_col;
	int* ms_branch_center_value_col;
	int* ms_branch_child_value_col;
	int* ms_branch_comparison;
	int ms_branch_count;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJCPBaselineRunStageSummary_t;

typedef struct ms_POSEJCPSeqBaselineRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int* ms_branch_child;
	int* ms_branch_center_key_col;
	int* ms_branch_child_key_col;
	int* ms_branch_center_value_col;
	int* ms_branch_child_value_col;
	int* ms_branch_comparison;
	int ms_branch_count;
	int ms_equality_rows;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJCPSeqBaselineRunStageSummary_t;

typedef struct ms_POSEJDDRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int ms_pair_left_child;
	int ms_pair_right_child;
	int ms_pair_center_key_col;
	int ms_pair_right_center_key_col;
	int ms_pair_left_key_col;
	int ms_pair_right_key_col;
	int ms_pair_left_value_col;
	int ms_pair_right_value_col;
	int ms_pair_comparison;
	int* ms_ordinary_child;
	int* ms_ordinary_center_key_col;
	int* ms_ordinary_child_key_col;
	int ms_ordinary_count;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJDDRunStageSummary_t;

typedef struct ms_POSEJDDBaselineRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int ms_pair_left_child;
	int ms_pair_right_child;
	int ms_pair_center_key_col;
	int ms_pair_right_center_key_col;
	int ms_pair_left_key_col;
	int ms_pair_right_key_col;
	int ms_pair_left_value_col;
	int ms_pair_right_value_col;
	int ms_pair_comparison;
	int* ms_ordinary_child;
	int* ms_ordinary_center_key_col;
	int* ms_ordinary_child_key_col;
	int ms_ordinary_count;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJDDBaselineRunStageSummary_t;

typedef struct ms_POSEJDDSeqBaselineRunStageSummary_t {
	sgx_status_t ms_retval;
	int ms_threads;
	int* ms_tables_flat;
	int ms_flat_len;
	int* ms_table_offsets;
	int* ms_table_rows;
	int* ms_table_cols;
	int ms_table_count;
	int ms_root;
	int ms_pair_left_child;
	int ms_pair_right_child;
	int ms_pair_center_key_col;
	int ms_pair_right_center_key_col;
	int ms_pair_left_key_col;
	int ms_pair_right_key_col;
	int ms_pair_left_value_col;
	int ms_pair_right_value_col;
	int ms_pair_comparison;
	int* ms_ordinary_child;
	int* ms_ordinary_center_key_col;
	int* ms_ordinary_child_key_col;
	int ms_ordinary_count;
	int ms_equality_rows;
	int* ms_ret_rows;
	int* ms_ret_cols;
	double* ms_stage_ms;
	int ms_stage_count;
} ms_POSEJDDSeqBaselineRunStageSummary_t;

typedef struct ms_ocall_print_t {
	const char* ms_s;
} ms_ocall_print_t;

typedef struct ms_ocall_now_ms_t {
	double* ms_out_ms;
} ms_ocall_now_ms_t;

typedef struct ms_sgx_oc_cpuidex_t {
	int* ms_cpuinfo;
	int ms_leaf;
	int ms_subleaf;
} ms_sgx_oc_cpuidex_t;

typedef struct ms_sgx_thread_wait_untrusted_event_ocall_t {
	int ms_retval;
	const void* ms_self;
} ms_sgx_thread_wait_untrusted_event_ocall_t;

typedef struct ms_sgx_thread_set_untrusted_event_ocall_t {
	int ms_retval;
	const void* ms_waiter;
} ms_sgx_thread_set_untrusted_event_ocall_t;

typedef struct ms_sgx_thread_setwait_untrusted_events_ocall_t {
	int ms_retval;
	const void* ms_waiter;
	const void* ms_self;
} ms_sgx_thread_setwait_untrusted_events_ocall_t;

typedef struct ms_sgx_thread_set_multiple_untrusted_events_ocall_t {
	int ms_retval;
	const void** ms_waiters;
	size_t ms_total;
} ms_sgx_thread_set_multiple_untrusted_events_ocall_t;

typedef struct ms_pthread_wait_timeout_ocall_t {
	int ms_retval;
	unsigned long long ms_waiter;
	unsigned long long ms_timeout;
} ms_pthread_wait_timeout_ocall_t;

typedef struct ms_pthread_create_ocall_t {
	int ms_retval;
	unsigned long long ms_self;
} ms_pthread_create_ocall_t;

typedef struct ms_pthread_wakeup_ocall_t {
	int ms_retval;
	unsigned long long ms_waiter;
} ms_pthread_wakeup_ocall_t;

static sgx_status_t SGX_CDECL Enclave_ocall_print(void* pms)
{
	ms_ocall_print_t* ms = SGX_CAST(ms_ocall_print_t*, pms);
	ocall_print(ms->ms_s);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_ocall_now_ms(void* pms)
{
	ms_ocall_now_ms_t* ms = SGX_CAST(ms_ocall_now_ms_t*, pms);
	ocall_now_ms(ms->ms_out_ms);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_oc_cpuidex(void* pms)
{
	ms_sgx_oc_cpuidex_t* ms = SGX_CAST(ms_sgx_oc_cpuidex_t*, pms);
	sgx_oc_cpuidex(ms->ms_cpuinfo, ms->ms_leaf, ms->ms_subleaf);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_wait_untrusted_event_ocall(void* pms)
{
	ms_sgx_thread_wait_untrusted_event_ocall_t* ms = SGX_CAST(ms_sgx_thread_wait_untrusted_event_ocall_t*, pms);
	ms->ms_retval = sgx_thread_wait_untrusted_event_ocall(ms->ms_self);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_set_untrusted_event_ocall(void* pms)
{
	ms_sgx_thread_set_untrusted_event_ocall_t* ms = SGX_CAST(ms_sgx_thread_set_untrusted_event_ocall_t*, pms);
	ms->ms_retval = sgx_thread_set_untrusted_event_ocall(ms->ms_waiter);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_setwait_untrusted_events_ocall(void* pms)
{
	ms_sgx_thread_setwait_untrusted_events_ocall_t* ms = SGX_CAST(ms_sgx_thread_setwait_untrusted_events_ocall_t*, pms);
	ms->ms_retval = sgx_thread_setwait_untrusted_events_ocall(ms->ms_waiter, ms->ms_self);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_sgx_thread_set_multiple_untrusted_events_ocall(void* pms)
{
	ms_sgx_thread_set_multiple_untrusted_events_ocall_t* ms = SGX_CAST(ms_sgx_thread_set_multiple_untrusted_events_ocall_t*, pms);
	ms->ms_retval = sgx_thread_set_multiple_untrusted_events_ocall(ms->ms_waiters, ms->ms_total);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_pthread_wait_timeout_ocall(void* pms)
{
	ms_pthread_wait_timeout_ocall_t* ms = SGX_CAST(ms_pthread_wait_timeout_ocall_t*, pms);
	ms->ms_retval = pthread_wait_timeout_ocall(ms->ms_waiter, ms->ms_timeout);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_pthread_create_ocall(void* pms)
{
	ms_pthread_create_ocall_t* ms = SGX_CAST(ms_pthread_create_ocall_t*, pms);
	ms->ms_retval = pthread_create_ocall(ms->ms_self);

	return SGX_SUCCESS;
}

static sgx_status_t SGX_CDECL Enclave_pthread_wakeup_ocall(void* pms)
{
	ms_pthread_wakeup_ocall_t* ms = SGX_CAST(ms_pthread_wakeup_ocall_t*, pms);
	ms->ms_retval = pthread_wakeup_ocall(ms->ms_waiter);

	return SGX_SUCCESS;
}

static const struct {
	size_t nr_ocall;
	void * table[10];
} ocall_table_Enclave = {
	10,
	{
		(void*)Enclave_ocall_print,
		(void*)Enclave_ocall_now_ms,
		(void*)Enclave_sgx_oc_cpuidex,
		(void*)Enclave_sgx_thread_wait_untrusted_event_ocall,
		(void*)Enclave_sgx_thread_set_untrusted_event_ocall,
		(void*)Enclave_sgx_thread_setwait_untrusted_events_ocall,
		(void*)Enclave_sgx_thread_set_multiple_untrusted_events_ocall,
		(void*)Enclave_pthread_wait_timeout_ocall,
		(void*)Enclave_pthread_create_ocall,
		(void*)Enclave_pthread_wakeup_ocall,
	}
};
sgx_status_t empty_ecall(sgx_enclave_id_t eid, sgx_status_t* retval, int threads)
{
	sgx_status_t status;
	ms_empty_ecall_t ms;
	ms.ms_threads = threads;
	status = sgx_ecall(eid, 0, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t AcyclicJoinRun(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* result, int max_size, int* ret_rows, int* ret_cols)
{
	sgx_status_t status;
	ms_AcyclicJoinRun_t ms;
	ms.ms_threads = threads;
	ms.ms_mode = mode;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_parent = parent;
	ms.ms_root = root;
	ms.ms_join_col_parent = join_col_parent;
	ms.ms_join_col_child = join_col_child;
	ms.ms_table_keys = table_keys;
	ms.ms_tau_or_out_size = tau_or_out_size;
	ms.ms_materialize_padding = materialize_padding;
	ms.ms_do_epsilon = do_epsilon;
	ms.ms_do_delta = do_delta;
	ms.ms_result = result;
	ms.ms_max_size = max_size;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	status = sgx_ecall(eid, 1, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t AcyclicJoinRunSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols)
{
	sgx_status_t status;
	ms_AcyclicJoinRunSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_mode = mode;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_parent = parent;
	ms.ms_root = root;
	ms.ms_join_col_parent = join_col_parent;
	ms.ms_join_col_child = join_col_child;
	ms.ms_table_keys = table_keys;
	ms.ms_tau_or_out_size = tau_or_out_size;
	ms.ms_materialize_padding = materialize_padding;
	ms.ms_do_epsilon = do_epsilon;
	ms.ms_do_delta = do_delta;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	status = sgx_ecall(eid, 2, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t AcyclicJoinRunProfile(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_AcyclicJoinRunProfile_t ms;
	ms.ms_threads = threads;
	ms.ms_mode = mode;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_parent = parent;
	ms.ms_root = root;
	ms.ms_join_col_parent = join_col_parent;
	ms.ms_join_col_child = join_col_child;
	ms.ms_table_keys = table_keys;
	ms.ms_tau_or_out_size = tau_or_out_size;
	ms.ms_materialize_padding = materialize_padding;
	ms.ms_do_epsilon = do_epsilon;
	ms.ms_do_delta = do_delta;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 3, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t AcyclicJoinRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int mode, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int* parent, int root, int* join_col_parent, int* join_col_child, int* table_keys, int tau_or_out_size, int materialize_padding, double do_epsilon, double do_delta, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_AcyclicJoinRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_mode = mode;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_parent = parent;
	ms.ms_root = root;
	ms.ms_join_col_parent = join_col_parent;
	ms.ms_join_col_child = join_col_child;
	ms.ms_table_keys = table_keys;
	ms.ms_tau_or_out_size = tau_or_out_size;
	ms.ms_materialize_padding = materialize_padding;
	ms.ms_do_epsilon = do_epsilon;
	ms.ms_do_delta = do_delta;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 4, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJCPRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJCPRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_branch_child = branch_child;
	ms.ms_branch_center_key_col = branch_center_key_col;
	ms.ms_branch_child_key_col = branch_child_key_col;
	ms.ms_branch_center_value_col = branch_center_value_col;
	ms.ms_branch_child_value_col = branch_child_value_col;
	ms.ms_branch_comparison = branch_comparison;
	ms.ms_branch_count = branch_count;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 5, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJCPBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJCPBaselineRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_branch_child = branch_child;
	ms.ms_branch_center_key_col = branch_center_key_col;
	ms.ms_branch_child_key_col = branch_child_key_col;
	ms.ms_branch_center_value_col = branch_center_value_col;
	ms.ms_branch_child_value_col = branch_child_value_col;
	ms.ms_branch_comparison = branch_comparison;
	ms.ms_branch_count = branch_count;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 6, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJCPSeqBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int* branch_child, int* branch_center_key_col, int* branch_child_key_col, int* branch_center_value_col, int* branch_child_value_col, int* branch_comparison, int branch_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJCPSeqBaselineRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_branch_child = branch_child;
	ms.ms_branch_center_key_col = branch_center_key_col;
	ms.ms_branch_child_key_col = branch_child_key_col;
	ms.ms_branch_center_value_col = branch_center_value_col;
	ms.ms_branch_child_value_col = branch_child_value_col;
	ms.ms_branch_comparison = branch_comparison;
	ms.ms_branch_count = branch_count;
	ms.ms_equality_rows = equality_rows;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 7, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJDDRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJDDRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_pair_left_child = pair_left_child;
	ms.ms_pair_right_child = pair_right_child;
	ms.ms_pair_center_key_col = pair_center_key_col;
	ms.ms_pair_right_center_key_col = pair_right_center_key_col;
	ms.ms_pair_left_key_col = pair_left_key_col;
	ms.ms_pair_right_key_col = pair_right_key_col;
	ms.ms_pair_left_value_col = pair_left_value_col;
	ms.ms_pair_right_value_col = pair_right_value_col;
	ms.ms_pair_comparison = pair_comparison;
	ms.ms_ordinary_child = ordinary_child;
	ms.ms_ordinary_center_key_col = ordinary_center_key_col;
	ms.ms_ordinary_child_key_col = ordinary_child_key_col;
	ms.ms_ordinary_count = ordinary_count;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 8, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJDDBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJDDBaselineRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_pair_left_child = pair_left_child;
	ms.ms_pair_right_child = pair_right_child;
	ms.ms_pair_center_key_col = pair_center_key_col;
	ms.ms_pair_right_center_key_col = pair_right_center_key_col;
	ms.ms_pair_left_key_col = pair_left_key_col;
	ms.ms_pair_right_key_col = pair_right_key_col;
	ms.ms_pair_left_value_col = pair_left_value_col;
	ms.ms_pair_right_value_col = pair_right_value_col;
	ms.ms_pair_comparison = pair_comparison;
	ms.ms_ordinary_child = ordinary_child;
	ms.ms_ordinary_center_key_col = ordinary_center_key_col;
	ms.ms_ordinary_child_key_col = ordinary_child_key_col;
	ms.ms_ordinary_count = ordinary_count;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 9, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

sgx_status_t POSEJDDSeqBaselineRunStageSummary(sgx_enclave_id_t eid, sgx_status_t* retval, int threads, int* tables_flat, int flat_len, int* table_offsets, int* table_rows, int* table_cols, int table_count, int root, int pair_left_child, int pair_right_child, int pair_center_key_col, int pair_right_center_key_col, int pair_left_key_col, int pair_right_key_col, int pair_left_value_col, int pair_right_value_col, int pair_comparison, int* ordinary_child, int* ordinary_center_key_col, int* ordinary_child_key_col, int ordinary_count, int equality_rows, int* ret_rows, int* ret_cols, double* stage_ms, int stage_count)
{
	sgx_status_t status;
	ms_POSEJDDSeqBaselineRunStageSummary_t ms;
	ms.ms_threads = threads;
	ms.ms_tables_flat = tables_flat;
	ms.ms_flat_len = flat_len;
	ms.ms_table_offsets = table_offsets;
	ms.ms_table_rows = table_rows;
	ms.ms_table_cols = table_cols;
	ms.ms_table_count = table_count;
	ms.ms_root = root;
	ms.ms_pair_left_child = pair_left_child;
	ms.ms_pair_right_child = pair_right_child;
	ms.ms_pair_center_key_col = pair_center_key_col;
	ms.ms_pair_right_center_key_col = pair_right_center_key_col;
	ms.ms_pair_left_key_col = pair_left_key_col;
	ms.ms_pair_right_key_col = pair_right_key_col;
	ms.ms_pair_left_value_col = pair_left_value_col;
	ms.ms_pair_right_value_col = pair_right_value_col;
	ms.ms_pair_comparison = pair_comparison;
	ms.ms_ordinary_child = ordinary_child;
	ms.ms_ordinary_center_key_col = ordinary_center_key_col;
	ms.ms_ordinary_child_key_col = ordinary_child_key_col;
	ms.ms_ordinary_count = ordinary_count;
	ms.ms_equality_rows = equality_rows;
	ms.ms_ret_rows = ret_rows;
	ms.ms_ret_cols = ret_cols;
	ms.ms_stage_ms = stage_ms;
	ms.ms_stage_count = stage_count;
	status = sgx_ecall(eid, 10, &ocall_table_Enclave, &ms);
	if (status == SGX_SUCCESS && retval) *retval = ms.ms_retval;
	return status;
}

