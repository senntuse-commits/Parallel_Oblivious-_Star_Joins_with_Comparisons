#include "Enclave_t.h"

#include "sgx_trts.h" /* for sgx_ocalloc, sgx_is_outside_enclave */
#include "sgx_lfence.h" /* for sgx_lfence */

#include <errno.h>
#include <mbusafecrt.h> /* for memcpy_s etc */
#include <stdlib.h> /* for malloc/free etc */

#define CHECK_REF_POINTER(ptr, siz) do {	\
	if (!(ptr) || ! sgx_is_outside_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define CHECK_UNIQUE_POINTER(ptr, siz) do {	\
	if ((ptr) && ! sgx_is_outside_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define CHECK_ENCLAVE_POINTER(ptr, siz) do {	\
	if ((ptr) && ! sgx_is_within_enclave((ptr), (siz)))	\
		return SGX_ERROR_INVALID_PARAMETER;\
} while (0)

#define ADD_ASSIGN_OVERFLOW(a, b) (	\
	((a) += (b)) < (b)	\
)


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

static sgx_status_t SGX_CDECL sgx_empty_ecall(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_empty_ecall_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_empty_ecall_t* ms = SGX_CAST(ms_empty_ecall_t*, pms);
	ms_empty_ecall_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_empty_ecall_t), ms, sizeof(ms_empty_ecall_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	sgx_status_t _in_retval;


	_in_retval = empty_ecall(__in_ms.ms_threads);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}

err:
	return status;
}

static sgx_status_t SGX_CDECL sgx_AcyclicJoinRun(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_AcyclicJoinRun_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_AcyclicJoinRun_t* ms = SGX_CAST(ms_AcyclicJoinRun_t*, pms);
	ms_AcyclicJoinRun_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_AcyclicJoinRun_t), ms, sizeof(ms_AcyclicJoinRun_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_parent = __in_ms.ms_parent;
	size_t _len_parent = _tmp_table_count * sizeof(int);
	int* _in_parent = NULL;
	int* _tmp_join_col_parent = __in_ms.ms_join_col_parent;
	size_t _len_join_col_parent = _tmp_table_count * sizeof(int);
	int* _in_join_col_parent = NULL;
	int* _tmp_join_col_child = __in_ms.ms_join_col_child;
	size_t _len_join_col_child = _tmp_table_count * sizeof(int);
	int* _in_join_col_child = NULL;
	int* _tmp_table_keys = __in_ms.ms_table_keys;
	size_t _len_table_keys = _tmp_table_count * sizeof(int);
	int* _in_table_keys = NULL;
	int* _tmp_result = __in_ms.ms_result;
	int _tmp_max_size = __in_ms.ms_max_size;
	size_t _len_result = _tmp_max_size * sizeof(int);
	int* _in_result = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_child) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_keys) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_keys))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_result) != 0 &&
		(size_t)_tmp_max_size > (SIZE_MAX / sizeof(*_tmp_result))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_parent, _len_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_parent, _len_join_col_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_child, _len_join_col_child);
	CHECK_UNIQUE_POINTER(_tmp_table_keys, _len_table_keys);
	CHECK_UNIQUE_POINTER(_tmp_result, _len_result);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_parent != NULL && _len_parent != 0) {
		if ( _len_parent % sizeof(*_tmp_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_parent = (int*)malloc(_len_parent);
		if (_in_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_parent, _len_parent, _tmp_parent, _len_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_parent != NULL && _len_join_col_parent != 0) {
		if ( _len_join_col_parent % sizeof(*_tmp_join_col_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_parent = (int*)malloc(_len_join_col_parent);
		if (_in_join_col_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_parent, _len_join_col_parent, _tmp_join_col_parent, _len_join_col_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_child != NULL && _len_join_col_child != 0) {
		if ( _len_join_col_child % sizeof(*_tmp_join_col_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_child = (int*)malloc(_len_join_col_child);
		if (_in_join_col_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_child, _len_join_col_child, _tmp_join_col_child, _len_join_col_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_keys != NULL && _len_table_keys != 0) {
		if ( _len_table_keys % sizeof(*_tmp_table_keys) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_keys = (int*)malloc(_len_table_keys);
		if (_in_table_keys == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_keys, _len_table_keys, _tmp_table_keys, _len_table_keys)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_result != NULL && _len_result != 0) {
		if ( _len_result % sizeof(*_tmp_result) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_result = (int*)malloc(_len_result)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_result, 0, _len_result);
	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	_in_retval = AcyclicJoinRun(__in_ms.ms_threads, __in_ms.ms_mode, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, _in_parent, __in_ms.ms_root, _in_join_col_parent, _in_join_col_child, _in_table_keys, __in_ms.ms_tau_or_out_size, __in_ms.ms_materialize_padding, __in_ms.ms_do_epsilon, __in_ms.ms_do_delta, _in_result, _tmp_max_size, _in_ret_rows, _in_ret_cols);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_result) {
		if (memcpy_verw_s(_tmp_result, _len_result, _in_result, _len_result)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_parent) free(_in_parent);
	if (_in_join_col_parent) free(_in_join_col_parent);
	if (_in_join_col_child) free(_in_join_col_child);
	if (_in_table_keys) free(_in_table_keys);
	if (_in_result) free(_in_result);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	return status;
}

static sgx_status_t SGX_CDECL sgx_AcyclicJoinRunSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_AcyclicJoinRunSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_AcyclicJoinRunSummary_t* ms = SGX_CAST(ms_AcyclicJoinRunSummary_t*, pms);
	ms_AcyclicJoinRunSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_AcyclicJoinRunSummary_t), ms, sizeof(ms_AcyclicJoinRunSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_parent = __in_ms.ms_parent;
	size_t _len_parent = _tmp_table_count * sizeof(int);
	int* _in_parent = NULL;
	int* _tmp_join_col_parent = __in_ms.ms_join_col_parent;
	size_t _len_join_col_parent = _tmp_table_count * sizeof(int);
	int* _in_join_col_parent = NULL;
	int* _tmp_join_col_child = __in_ms.ms_join_col_child;
	size_t _len_join_col_child = _tmp_table_count * sizeof(int);
	int* _in_join_col_child = NULL;
	int* _tmp_table_keys = __in_ms.ms_table_keys;
	size_t _len_table_keys = _tmp_table_count * sizeof(int);
	int* _in_table_keys = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_child) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_keys) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_keys))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_parent, _len_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_parent, _len_join_col_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_child, _len_join_col_child);
	CHECK_UNIQUE_POINTER(_tmp_table_keys, _len_table_keys);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_parent != NULL && _len_parent != 0) {
		if ( _len_parent % sizeof(*_tmp_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_parent = (int*)malloc(_len_parent);
		if (_in_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_parent, _len_parent, _tmp_parent, _len_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_parent != NULL && _len_join_col_parent != 0) {
		if ( _len_join_col_parent % sizeof(*_tmp_join_col_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_parent = (int*)malloc(_len_join_col_parent);
		if (_in_join_col_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_parent, _len_join_col_parent, _tmp_join_col_parent, _len_join_col_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_child != NULL && _len_join_col_child != 0) {
		if ( _len_join_col_child % sizeof(*_tmp_join_col_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_child = (int*)malloc(_len_join_col_child);
		if (_in_join_col_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_child, _len_join_col_child, _tmp_join_col_child, _len_join_col_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_keys != NULL && _len_table_keys != 0) {
		if ( _len_table_keys % sizeof(*_tmp_table_keys) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_keys = (int*)malloc(_len_table_keys);
		if (_in_table_keys == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_keys, _len_table_keys, _tmp_table_keys, _len_table_keys)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	_in_retval = AcyclicJoinRunSummary(__in_ms.ms_threads, __in_ms.ms_mode, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, _in_parent, __in_ms.ms_root, _in_join_col_parent, _in_join_col_child, _in_table_keys, __in_ms.ms_tau_or_out_size, __in_ms.ms_materialize_padding, __in_ms.ms_do_epsilon, __in_ms.ms_do_delta, _in_ret_rows, _in_ret_cols);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_parent) free(_in_parent);
	if (_in_join_col_parent) free(_in_join_col_parent);
	if (_in_join_col_child) free(_in_join_col_child);
	if (_in_table_keys) free(_in_table_keys);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	return status;
}

static sgx_status_t SGX_CDECL sgx_AcyclicJoinRunProfile(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_AcyclicJoinRunProfile_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_AcyclicJoinRunProfile_t* ms = SGX_CAST(ms_AcyclicJoinRunProfile_t*, pms);
	ms_AcyclicJoinRunProfile_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_AcyclicJoinRunProfile_t), ms, sizeof(ms_AcyclicJoinRunProfile_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_parent = __in_ms.ms_parent;
	size_t _len_parent = _tmp_table_count * sizeof(int);
	int* _in_parent = NULL;
	int* _tmp_join_col_parent = __in_ms.ms_join_col_parent;
	size_t _len_join_col_parent = _tmp_table_count * sizeof(int);
	int* _in_join_col_parent = NULL;
	int* _tmp_join_col_child = __in_ms.ms_join_col_child;
	size_t _len_join_col_child = _tmp_table_count * sizeof(int);
	int* _in_join_col_child = NULL;
	int* _tmp_table_keys = __in_ms.ms_table_keys;
	size_t _len_table_keys = _tmp_table_count * sizeof(int);
	int* _in_table_keys = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_child) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_keys) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_keys))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_parent, _len_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_parent, _len_join_col_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_child, _len_join_col_child);
	CHECK_UNIQUE_POINTER(_tmp_table_keys, _len_table_keys);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_parent != NULL && _len_parent != 0) {
		if ( _len_parent % sizeof(*_tmp_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_parent = (int*)malloc(_len_parent);
		if (_in_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_parent, _len_parent, _tmp_parent, _len_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_parent != NULL && _len_join_col_parent != 0) {
		if ( _len_join_col_parent % sizeof(*_tmp_join_col_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_parent = (int*)malloc(_len_join_col_parent);
		if (_in_join_col_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_parent, _len_join_col_parent, _tmp_join_col_parent, _len_join_col_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_child != NULL && _len_join_col_child != 0) {
		if ( _len_join_col_child % sizeof(*_tmp_join_col_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_child = (int*)malloc(_len_join_col_child);
		if (_in_join_col_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_child, _len_join_col_child, _tmp_join_col_child, _len_join_col_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_keys != NULL && _len_table_keys != 0) {
		if ( _len_table_keys % sizeof(*_tmp_table_keys) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_keys = (int*)malloc(_len_table_keys);
		if (_in_table_keys == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_keys, _len_table_keys, _tmp_table_keys, _len_table_keys)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = AcyclicJoinRunProfile(__in_ms.ms_threads, __in_ms.ms_mode, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, _in_parent, __in_ms.ms_root, _in_join_col_parent, _in_join_col_child, _in_table_keys, __in_ms.ms_tau_or_out_size, __in_ms.ms_materialize_padding, __in_ms.ms_do_epsilon, __in_ms.ms_do_delta, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_parent) free(_in_parent);
	if (_in_join_col_parent) free(_in_join_col_parent);
	if (_in_join_col_child) free(_in_join_col_child);
	if (_in_table_keys) free(_in_table_keys);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_AcyclicJoinRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_AcyclicJoinRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_AcyclicJoinRunStageSummary_t* ms = SGX_CAST(ms_AcyclicJoinRunStageSummary_t*, pms);
	ms_AcyclicJoinRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_AcyclicJoinRunStageSummary_t), ms, sizeof(ms_AcyclicJoinRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_parent = __in_ms.ms_parent;
	size_t _len_parent = _tmp_table_count * sizeof(int);
	int* _in_parent = NULL;
	int* _tmp_join_col_parent = __in_ms.ms_join_col_parent;
	size_t _len_join_col_parent = _tmp_table_count * sizeof(int);
	int* _in_join_col_parent = NULL;
	int* _tmp_join_col_child = __in_ms.ms_join_col_child;
	size_t _len_join_col_child = _tmp_table_count * sizeof(int);
	int* _in_join_col_child = NULL;
	int* _tmp_table_keys = __in_ms.ms_table_keys;
	size_t _len_table_keys = _tmp_table_count * sizeof(int);
	int* _in_table_keys = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_parent) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_parent))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_join_col_child) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_join_col_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_keys) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_keys))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_parent, _len_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_parent, _len_join_col_parent);
	CHECK_UNIQUE_POINTER(_tmp_join_col_child, _len_join_col_child);
	CHECK_UNIQUE_POINTER(_tmp_table_keys, _len_table_keys);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_parent != NULL && _len_parent != 0) {
		if ( _len_parent % sizeof(*_tmp_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_parent = (int*)malloc(_len_parent);
		if (_in_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_parent, _len_parent, _tmp_parent, _len_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_parent != NULL && _len_join_col_parent != 0) {
		if ( _len_join_col_parent % sizeof(*_tmp_join_col_parent) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_parent = (int*)malloc(_len_join_col_parent);
		if (_in_join_col_parent == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_parent, _len_join_col_parent, _tmp_join_col_parent, _len_join_col_parent)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_join_col_child != NULL && _len_join_col_child != 0) {
		if ( _len_join_col_child % sizeof(*_tmp_join_col_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_join_col_child = (int*)malloc(_len_join_col_child);
		if (_in_join_col_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_join_col_child, _len_join_col_child, _tmp_join_col_child, _len_join_col_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_keys != NULL && _len_table_keys != 0) {
		if ( _len_table_keys % sizeof(*_tmp_table_keys) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_keys = (int*)malloc(_len_table_keys);
		if (_in_table_keys == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_keys, _len_table_keys, _tmp_table_keys, _len_table_keys)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = AcyclicJoinRunStageSummary(__in_ms.ms_threads, __in_ms.ms_mode, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, _in_parent, __in_ms.ms_root, _in_join_col_parent, _in_join_col_child, _in_table_keys, __in_ms.ms_tau_or_out_size, __in_ms.ms_materialize_padding, __in_ms.ms_do_epsilon, __in_ms.ms_do_delta, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_parent) free(_in_parent);
	if (_in_join_col_parent) free(_in_join_col_parent);
	if (_in_join_col_child) free(_in_join_col_child);
	if (_in_table_keys) free(_in_table_keys);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJCPRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJCPRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJCPRunStageSummary_t* ms = SGX_CAST(ms_POSEJCPRunStageSummary_t*, pms);
	ms_POSEJCPRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJCPRunStageSummary_t), ms, sizeof(ms_POSEJCPRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_branch_child = __in_ms.ms_branch_child;
	int _tmp_branch_count = __in_ms.ms_branch_count;
	size_t _len_branch_child = _tmp_branch_count * sizeof(int);
	int* _in_branch_child = NULL;
	int* _tmp_branch_center_key_col = __in_ms.ms_branch_center_key_col;
	size_t _len_branch_center_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_key_col = NULL;
	int* _tmp_branch_child_key_col = __in_ms.ms_branch_child_key_col;
	size_t _len_branch_child_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_key_col = NULL;
	int* _tmp_branch_center_value_col = __in_ms.ms_branch_center_value_col;
	size_t _len_branch_center_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_value_col = NULL;
	int* _tmp_branch_child_value_col = __in_ms.ms_branch_child_value_col;
	size_t _len_branch_child_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_value_col = NULL;
	int* _tmp_branch_comparison = __in_ms.ms_branch_comparison;
	size_t _len_branch_comparison = _tmp_branch_count * sizeof(int);
	int* _in_branch_comparison = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_comparison) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_comparison))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_branch_child, _len_branch_child);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_key_col, _len_branch_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_key_col, _len_branch_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_value_col, _len_branch_center_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_value_col, _len_branch_child_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_comparison, _len_branch_comparison);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child != NULL && _len_branch_child != 0) {
		if ( _len_branch_child % sizeof(*_tmp_branch_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child = (int*)malloc(_len_branch_child);
		if (_in_branch_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child, _len_branch_child, _tmp_branch_child, _len_branch_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_key_col != NULL && _len_branch_center_key_col != 0) {
		if ( _len_branch_center_key_col % sizeof(*_tmp_branch_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_key_col = (int*)malloc(_len_branch_center_key_col);
		if (_in_branch_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_key_col, _len_branch_center_key_col, _tmp_branch_center_key_col, _len_branch_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_key_col != NULL && _len_branch_child_key_col != 0) {
		if ( _len_branch_child_key_col % sizeof(*_tmp_branch_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_key_col = (int*)malloc(_len_branch_child_key_col);
		if (_in_branch_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_key_col, _len_branch_child_key_col, _tmp_branch_child_key_col, _len_branch_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_value_col != NULL && _len_branch_center_value_col != 0) {
		if ( _len_branch_center_value_col % sizeof(*_tmp_branch_center_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_value_col = (int*)malloc(_len_branch_center_value_col);
		if (_in_branch_center_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_value_col, _len_branch_center_value_col, _tmp_branch_center_value_col, _len_branch_center_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_value_col != NULL && _len_branch_child_value_col != 0) {
		if ( _len_branch_child_value_col % sizeof(*_tmp_branch_child_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_value_col = (int*)malloc(_len_branch_child_value_col);
		if (_in_branch_child_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_value_col, _len_branch_child_value_col, _tmp_branch_child_value_col, _len_branch_child_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_comparison != NULL && _len_branch_comparison != 0) {
		if ( _len_branch_comparison % sizeof(*_tmp_branch_comparison) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_comparison = (int*)malloc(_len_branch_comparison);
		if (_in_branch_comparison == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_comparison, _len_branch_comparison, _tmp_branch_comparison, _len_branch_comparison)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJCPRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, _in_branch_child, _in_branch_center_key_col, _in_branch_child_key_col, _in_branch_center_value_col, _in_branch_child_value_col, _in_branch_comparison, _tmp_branch_count, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_branch_child) free(_in_branch_child);
	if (_in_branch_center_key_col) free(_in_branch_center_key_col);
	if (_in_branch_child_key_col) free(_in_branch_child_key_col);
	if (_in_branch_center_value_col) free(_in_branch_center_value_col);
	if (_in_branch_child_value_col) free(_in_branch_child_value_col);
	if (_in_branch_comparison) free(_in_branch_comparison);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJCPBaselineRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJCPBaselineRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJCPBaselineRunStageSummary_t* ms = SGX_CAST(ms_POSEJCPBaselineRunStageSummary_t*, pms);
	ms_POSEJCPBaselineRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJCPBaselineRunStageSummary_t), ms, sizeof(ms_POSEJCPBaselineRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_branch_child = __in_ms.ms_branch_child;
	int _tmp_branch_count = __in_ms.ms_branch_count;
	size_t _len_branch_child = _tmp_branch_count * sizeof(int);
	int* _in_branch_child = NULL;
	int* _tmp_branch_center_key_col = __in_ms.ms_branch_center_key_col;
	size_t _len_branch_center_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_key_col = NULL;
	int* _tmp_branch_child_key_col = __in_ms.ms_branch_child_key_col;
	size_t _len_branch_child_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_key_col = NULL;
	int* _tmp_branch_center_value_col = __in_ms.ms_branch_center_value_col;
	size_t _len_branch_center_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_value_col = NULL;
	int* _tmp_branch_child_value_col = __in_ms.ms_branch_child_value_col;
	size_t _len_branch_child_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_value_col = NULL;
	int* _tmp_branch_comparison = __in_ms.ms_branch_comparison;
	size_t _len_branch_comparison = _tmp_branch_count * sizeof(int);
	int* _in_branch_comparison = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_comparison) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_comparison))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_branch_child, _len_branch_child);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_key_col, _len_branch_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_key_col, _len_branch_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_value_col, _len_branch_center_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_value_col, _len_branch_child_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_comparison, _len_branch_comparison);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child != NULL && _len_branch_child != 0) {
		if ( _len_branch_child % sizeof(*_tmp_branch_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child = (int*)malloc(_len_branch_child);
		if (_in_branch_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child, _len_branch_child, _tmp_branch_child, _len_branch_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_key_col != NULL && _len_branch_center_key_col != 0) {
		if ( _len_branch_center_key_col % sizeof(*_tmp_branch_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_key_col = (int*)malloc(_len_branch_center_key_col);
		if (_in_branch_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_key_col, _len_branch_center_key_col, _tmp_branch_center_key_col, _len_branch_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_key_col != NULL && _len_branch_child_key_col != 0) {
		if ( _len_branch_child_key_col % sizeof(*_tmp_branch_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_key_col = (int*)malloc(_len_branch_child_key_col);
		if (_in_branch_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_key_col, _len_branch_child_key_col, _tmp_branch_child_key_col, _len_branch_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_value_col != NULL && _len_branch_center_value_col != 0) {
		if ( _len_branch_center_value_col % sizeof(*_tmp_branch_center_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_value_col = (int*)malloc(_len_branch_center_value_col);
		if (_in_branch_center_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_value_col, _len_branch_center_value_col, _tmp_branch_center_value_col, _len_branch_center_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_value_col != NULL && _len_branch_child_value_col != 0) {
		if ( _len_branch_child_value_col % sizeof(*_tmp_branch_child_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_value_col = (int*)malloc(_len_branch_child_value_col);
		if (_in_branch_child_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_value_col, _len_branch_child_value_col, _tmp_branch_child_value_col, _len_branch_child_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_comparison != NULL && _len_branch_comparison != 0) {
		if ( _len_branch_comparison % sizeof(*_tmp_branch_comparison) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_comparison = (int*)malloc(_len_branch_comparison);
		if (_in_branch_comparison == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_comparison, _len_branch_comparison, _tmp_branch_comparison, _len_branch_comparison)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJCPBaselineRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, _in_branch_child, _in_branch_center_key_col, _in_branch_child_key_col, _in_branch_center_value_col, _in_branch_child_value_col, _in_branch_comparison, _tmp_branch_count, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_branch_child) free(_in_branch_child);
	if (_in_branch_center_key_col) free(_in_branch_center_key_col);
	if (_in_branch_child_key_col) free(_in_branch_child_key_col);
	if (_in_branch_center_value_col) free(_in_branch_center_value_col);
	if (_in_branch_child_value_col) free(_in_branch_child_value_col);
	if (_in_branch_comparison) free(_in_branch_comparison);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJCPSeqBaselineRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJCPSeqBaselineRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJCPSeqBaselineRunStageSummary_t* ms = SGX_CAST(ms_POSEJCPSeqBaselineRunStageSummary_t*, pms);
	ms_POSEJCPSeqBaselineRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJCPSeqBaselineRunStageSummary_t), ms, sizeof(ms_POSEJCPSeqBaselineRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_branch_child = __in_ms.ms_branch_child;
	int _tmp_branch_count = __in_ms.ms_branch_count;
	size_t _len_branch_child = _tmp_branch_count * sizeof(int);
	int* _in_branch_child = NULL;
	int* _tmp_branch_center_key_col = __in_ms.ms_branch_center_key_col;
	size_t _len_branch_center_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_key_col = NULL;
	int* _tmp_branch_child_key_col = __in_ms.ms_branch_child_key_col;
	size_t _len_branch_child_key_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_key_col = NULL;
	int* _tmp_branch_center_value_col = __in_ms.ms_branch_center_value_col;
	size_t _len_branch_center_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_center_value_col = NULL;
	int* _tmp_branch_child_value_col = __in_ms.ms_branch_child_value_col;
	size_t _len_branch_child_value_col = _tmp_branch_count * sizeof(int);
	int* _in_branch_child_value_col = NULL;
	int* _tmp_branch_comparison = __in_ms.ms_branch_comparison;
	size_t _len_branch_comparison = _tmp_branch_count * sizeof(int);
	int* _in_branch_comparison = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_key_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_center_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_center_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_child_value_col) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_child_value_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_branch_comparison) != 0 &&
		(size_t)_tmp_branch_count > (SIZE_MAX / sizeof(*_tmp_branch_comparison))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_branch_child, _len_branch_child);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_key_col, _len_branch_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_key_col, _len_branch_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_center_value_col, _len_branch_center_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_child_value_col, _len_branch_child_value_col);
	CHECK_UNIQUE_POINTER(_tmp_branch_comparison, _len_branch_comparison);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child != NULL && _len_branch_child != 0) {
		if ( _len_branch_child % sizeof(*_tmp_branch_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child = (int*)malloc(_len_branch_child);
		if (_in_branch_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child, _len_branch_child, _tmp_branch_child, _len_branch_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_key_col != NULL && _len_branch_center_key_col != 0) {
		if ( _len_branch_center_key_col % sizeof(*_tmp_branch_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_key_col = (int*)malloc(_len_branch_center_key_col);
		if (_in_branch_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_key_col, _len_branch_center_key_col, _tmp_branch_center_key_col, _len_branch_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_key_col != NULL && _len_branch_child_key_col != 0) {
		if ( _len_branch_child_key_col % sizeof(*_tmp_branch_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_key_col = (int*)malloc(_len_branch_child_key_col);
		if (_in_branch_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_key_col, _len_branch_child_key_col, _tmp_branch_child_key_col, _len_branch_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_center_value_col != NULL && _len_branch_center_value_col != 0) {
		if ( _len_branch_center_value_col % sizeof(*_tmp_branch_center_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_center_value_col = (int*)malloc(_len_branch_center_value_col);
		if (_in_branch_center_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_center_value_col, _len_branch_center_value_col, _tmp_branch_center_value_col, _len_branch_center_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_child_value_col != NULL && _len_branch_child_value_col != 0) {
		if ( _len_branch_child_value_col % sizeof(*_tmp_branch_child_value_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_child_value_col = (int*)malloc(_len_branch_child_value_col);
		if (_in_branch_child_value_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_child_value_col, _len_branch_child_value_col, _tmp_branch_child_value_col, _len_branch_child_value_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_branch_comparison != NULL && _len_branch_comparison != 0) {
		if ( _len_branch_comparison % sizeof(*_tmp_branch_comparison) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_branch_comparison = (int*)malloc(_len_branch_comparison);
		if (_in_branch_comparison == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_branch_comparison, _len_branch_comparison, _tmp_branch_comparison, _len_branch_comparison)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJCPSeqBaselineRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, _in_branch_child, _in_branch_center_key_col, _in_branch_child_key_col, _in_branch_center_value_col, _in_branch_child_value_col, _in_branch_comparison, _tmp_branch_count, __in_ms.ms_equality_rows, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_branch_child) free(_in_branch_child);
	if (_in_branch_center_key_col) free(_in_branch_center_key_col);
	if (_in_branch_child_key_col) free(_in_branch_child_key_col);
	if (_in_branch_center_value_col) free(_in_branch_center_value_col);
	if (_in_branch_child_value_col) free(_in_branch_child_value_col);
	if (_in_branch_comparison) free(_in_branch_comparison);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJDDRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJDDRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJDDRunStageSummary_t* ms = SGX_CAST(ms_POSEJDDRunStageSummary_t*, pms);
	ms_POSEJDDRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJDDRunStageSummary_t), ms, sizeof(ms_POSEJDDRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_ordinary_child = __in_ms.ms_ordinary_child;
	int _tmp_ordinary_count = __in_ms.ms_ordinary_count;
	size_t _len_ordinary_child = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child = NULL;
	int* _tmp_ordinary_center_key_col = __in_ms.ms_ordinary_center_key_col;
	size_t _len_ordinary_center_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_center_key_col = NULL;
	int* _tmp_ordinary_child_key_col = __in_ms.ms_ordinary_child_key_col;
	size_t _len_ordinary_child_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child_key_col = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_center_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child, _len_ordinary_child);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_center_key_col, _len_ordinary_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child_key_col, _len_ordinary_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child != NULL && _len_ordinary_child != 0) {
		if ( _len_ordinary_child % sizeof(*_tmp_ordinary_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child = (int*)malloc(_len_ordinary_child);
		if (_in_ordinary_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child, _len_ordinary_child, _tmp_ordinary_child, _len_ordinary_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_center_key_col != NULL && _len_ordinary_center_key_col != 0) {
		if ( _len_ordinary_center_key_col % sizeof(*_tmp_ordinary_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_center_key_col = (int*)malloc(_len_ordinary_center_key_col);
		if (_in_ordinary_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_center_key_col, _len_ordinary_center_key_col, _tmp_ordinary_center_key_col, _len_ordinary_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child_key_col != NULL && _len_ordinary_child_key_col != 0) {
		if ( _len_ordinary_child_key_col % sizeof(*_tmp_ordinary_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child_key_col = (int*)malloc(_len_ordinary_child_key_col);
		if (_in_ordinary_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child_key_col, _len_ordinary_child_key_col, _tmp_ordinary_child_key_col, _len_ordinary_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJDDRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, __in_ms.ms_pair_left_child, __in_ms.ms_pair_right_child, __in_ms.ms_pair_center_key_col, __in_ms.ms_pair_right_center_key_col, __in_ms.ms_pair_left_key_col, __in_ms.ms_pair_right_key_col, __in_ms.ms_pair_left_value_col, __in_ms.ms_pair_right_value_col, __in_ms.ms_pair_comparison, _in_ordinary_child, _in_ordinary_center_key_col, _in_ordinary_child_key_col, _tmp_ordinary_count, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_ordinary_child) free(_in_ordinary_child);
	if (_in_ordinary_center_key_col) free(_in_ordinary_center_key_col);
	if (_in_ordinary_child_key_col) free(_in_ordinary_child_key_col);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJDDBaselineRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJDDBaselineRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJDDBaselineRunStageSummary_t* ms = SGX_CAST(ms_POSEJDDBaselineRunStageSummary_t*, pms);
	ms_POSEJDDBaselineRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJDDBaselineRunStageSummary_t), ms, sizeof(ms_POSEJDDBaselineRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_ordinary_child = __in_ms.ms_ordinary_child;
	int _tmp_ordinary_count = __in_ms.ms_ordinary_count;
	size_t _len_ordinary_child = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child = NULL;
	int* _tmp_ordinary_center_key_col = __in_ms.ms_ordinary_center_key_col;
	size_t _len_ordinary_center_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_center_key_col = NULL;
	int* _tmp_ordinary_child_key_col = __in_ms.ms_ordinary_child_key_col;
	size_t _len_ordinary_child_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child_key_col = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_center_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child, _len_ordinary_child);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_center_key_col, _len_ordinary_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child_key_col, _len_ordinary_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child != NULL && _len_ordinary_child != 0) {
		if ( _len_ordinary_child % sizeof(*_tmp_ordinary_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child = (int*)malloc(_len_ordinary_child);
		if (_in_ordinary_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child, _len_ordinary_child, _tmp_ordinary_child, _len_ordinary_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_center_key_col != NULL && _len_ordinary_center_key_col != 0) {
		if ( _len_ordinary_center_key_col % sizeof(*_tmp_ordinary_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_center_key_col = (int*)malloc(_len_ordinary_center_key_col);
		if (_in_ordinary_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_center_key_col, _len_ordinary_center_key_col, _tmp_ordinary_center_key_col, _len_ordinary_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child_key_col != NULL && _len_ordinary_child_key_col != 0) {
		if ( _len_ordinary_child_key_col % sizeof(*_tmp_ordinary_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child_key_col = (int*)malloc(_len_ordinary_child_key_col);
		if (_in_ordinary_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child_key_col, _len_ordinary_child_key_col, _tmp_ordinary_child_key_col, _len_ordinary_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJDDBaselineRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, __in_ms.ms_pair_left_child, __in_ms.ms_pair_right_child, __in_ms.ms_pair_center_key_col, __in_ms.ms_pair_right_center_key_col, __in_ms.ms_pair_left_key_col, __in_ms.ms_pair_right_key_col, __in_ms.ms_pair_left_value_col, __in_ms.ms_pair_right_value_col, __in_ms.ms_pair_comparison, _in_ordinary_child, _in_ordinary_center_key_col, _in_ordinary_child_key_col, _tmp_ordinary_count, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_ordinary_child) free(_in_ordinary_child);
	if (_in_ordinary_center_key_col) free(_in_ordinary_center_key_col);
	if (_in_ordinary_child_key_col) free(_in_ordinary_child_key_col);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

static sgx_status_t SGX_CDECL sgx_POSEJDDSeqBaselineRunStageSummary(void* pms)
{
	CHECK_REF_POINTER(pms, sizeof(ms_POSEJDDSeqBaselineRunStageSummary_t));
	//
	// fence after pointer checks
	//
	sgx_lfence();
	ms_POSEJDDSeqBaselineRunStageSummary_t* ms = SGX_CAST(ms_POSEJDDSeqBaselineRunStageSummary_t*, pms);
	ms_POSEJDDSeqBaselineRunStageSummary_t __in_ms;
	if (memcpy_s(&__in_ms, sizeof(ms_POSEJDDSeqBaselineRunStageSummary_t), ms, sizeof(ms_POSEJDDSeqBaselineRunStageSummary_t))) {
		return SGX_ERROR_UNEXPECTED;
	}
	sgx_status_t status = SGX_SUCCESS;
	int* _tmp_tables_flat = __in_ms.ms_tables_flat;
	int _tmp_flat_len = __in_ms.ms_flat_len;
	size_t _len_tables_flat = _tmp_flat_len * sizeof(int);
	int* _in_tables_flat = NULL;
	int* _tmp_table_offsets = __in_ms.ms_table_offsets;
	int _tmp_table_count = __in_ms.ms_table_count;
	size_t _len_table_offsets = _tmp_table_count * sizeof(int);
	int* _in_table_offsets = NULL;
	int* _tmp_table_rows = __in_ms.ms_table_rows;
	size_t _len_table_rows = _tmp_table_count * sizeof(int);
	int* _in_table_rows = NULL;
	int* _tmp_table_cols = __in_ms.ms_table_cols;
	size_t _len_table_cols = _tmp_table_count * sizeof(int);
	int* _in_table_cols = NULL;
	int* _tmp_ordinary_child = __in_ms.ms_ordinary_child;
	int _tmp_ordinary_count = __in_ms.ms_ordinary_count;
	size_t _len_ordinary_child = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child = NULL;
	int* _tmp_ordinary_center_key_col = __in_ms.ms_ordinary_center_key_col;
	size_t _len_ordinary_center_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_center_key_col = NULL;
	int* _tmp_ordinary_child_key_col = __in_ms.ms_ordinary_child_key_col;
	size_t _len_ordinary_child_key_col = _tmp_ordinary_count * sizeof(int);
	int* _in_ordinary_child_key_col = NULL;
	int* _tmp_ret_rows = __in_ms.ms_ret_rows;
	size_t _len_ret_rows = sizeof(int);
	int* _in_ret_rows = NULL;
	int* _tmp_ret_cols = __in_ms.ms_ret_cols;
	size_t _len_ret_cols = sizeof(int);
	int* _in_ret_cols = NULL;
	double* _tmp_stage_ms = __in_ms.ms_stage_ms;
	int _tmp_stage_count = __in_ms.ms_stage_count;
	size_t _len_stage_ms = _tmp_stage_count * sizeof(double);
	double* _in_stage_ms = NULL;
	sgx_status_t _in_retval;

	if (sizeof(*_tmp_tables_flat) != 0 &&
		(size_t)_tmp_flat_len > (SIZE_MAX / sizeof(*_tmp_tables_flat))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_offsets) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_offsets))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_rows) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_rows))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_table_cols) != 0 &&
		(size_t)_tmp_table_count > (SIZE_MAX / sizeof(*_tmp_table_cols))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_center_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_center_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_ordinary_child_key_col) != 0 &&
		(size_t)_tmp_ordinary_count > (SIZE_MAX / sizeof(*_tmp_ordinary_child_key_col))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	if (sizeof(*_tmp_stage_ms) != 0 &&
		(size_t)_tmp_stage_count > (SIZE_MAX / sizeof(*_tmp_stage_ms))) {
		return SGX_ERROR_INVALID_PARAMETER;
	}

	CHECK_UNIQUE_POINTER(_tmp_tables_flat, _len_tables_flat);
	CHECK_UNIQUE_POINTER(_tmp_table_offsets, _len_table_offsets);
	CHECK_UNIQUE_POINTER(_tmp_table_rows, _len_table_rows);
	CHECK_UNIQUE_POINTER(_tmp_table_cols, _len_table_cols);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child, _len_ordinary_child);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_center_key_col, _len_ordinary_center_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ordinary_child_key_col, _len_ordinary_child_key_col);
	CHECK_UNIQUE_POINTER(_tmp_ret_rows, _len_ret_rows);
	CHECK_UNIQUE_POINTER(_tmp_ret_cols, _len_ret_cols);
	CHECK_UNIQUE_POINTER(_tmp_stage_ms, _len_stage_ms);

	//
	// fence after pointer checks
	//
	sgx_lfence();

	if (_tmp_tables_flat != NULL && _len_tables_flat != 0) {
		if ( _len_tables_flat % sizeof(*_tmp_tables_flat) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_tables_flat = (int*)malloc(_len_tables_flat);
		if (_in_tables_flat == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_tables_flat, _len_tables_flat, _tmp_tables_flat, _len_tables_flat)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_offsets != NULL && _len_table_offsets != 0) {
		if ( _len_table_offsets % sizeof(*_tmp_table_offsets) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_offsets = (int*)malloc(_len_table_offsets);
		if (_in_table_offsets == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_offsets, _len_table_offsets, _tmp_table_offsets, _len_table_offsets)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_rows != NULL && _len_table_rows != 0) {
		if ( _len_table_rows % sizeof(*_tmp_table_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_rows = (int*)malloc(_len_table_rows);
		if (_in_table_rows == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_rows, _len_table_rows, _tmp_table_rows, _len_table_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_table_cols != NULL && _len_table_cols != 0) {
		if ( _len_table_cols % sizeof(*_tmp_table_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_table_cols = (int*)malloc(_len_table_cols);
		if (_in_table_cols == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_table_cols, _len_table_cols, _tmp_table_cols, _len_table_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child != NULL && _len_ordinary_child != 0) {
		if ( _len_ordinary_child % sizeof(*_tmp_ordinary_child) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child = (int*)malloc(_len_ordinary_child);
		if (_in_ordinary_child == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child, _len_ordinary_child, _tmp_ordinary_child, _len_ordinary_child)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_center_key_col != NULL && _len_ordinary_center_key_col != 0) {
		if ( _len_ordinary_center_key_col % sizeof(*_tmp_ordinary_center_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_center_key_col = (int*)malloc(_len_ordinary_center_key_col);
		if (_in_ordinary_center_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_center_key_col, _len_ordinary_center_key_col, _tmp_ordinary_center_key_col, _len_ordinary_center_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ordinary_child_key_col != NULL && _len_ordinary_child_key_col != 0) {
		if ( _len_ordinary_child_key_col % sizeof(*_tmp_ordinary_child_key_col) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		_in_ordinary_child_key_col = (int*)malloc(_len_ordinary_child_key_col);
		if (_in_ordinary_child_key_col == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		if (memcpy_s(_in_ordinary_child_key_col, _len_ordinary_child_key_col, _tmp_ordinary_child_key_col, _len_ordinary_child_key_col)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}

	}
	if (_tmp_ret_rows != NULL && _len_ret_rows != 0) {
		if ( _len_ret_rows % sizeof(*_tmp_ret_rows) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_rows = (int*)malloc(_len_ret_rows)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_rows, 0, _len_ret_rows);
	}
	if (_tmp_ret_cols != NULL && _len_ret_cols != 0) {
		if ( _len_ret_cols % sizeof(*_tmp_ret_cols) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_ret_cols = (int*)malloc(_len_ret_cols)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_ret_cols, 0, _len_ret_cols);
	}
	if (_tmp_stage_ms != NULL && _len_stage_ms != 0) {
		if ( _len_stage_ms % sizeof(*_tmp_stage_ms) != 0)
		{
			status = SGX_ERROR_INVALID_PARAMETER;
			goto err;
		}
		if ((_in_stage_ms = (double*)malloc(_len_stage_ms)) == NULL) {
			status = SGX_ERROR_OUT_OF_MEMORY;
			goto err;
		}

		memset((void*)_in_stage_ms, 0, _len_stage_ms);
	}
	_in_retval = POSEJDDSeqBaselineRunStageSummary(__in_ms.ms_threads, _in_tables_flat, _tmp_flat_len, _in_table_offsets, _in_table_rows, _in_table_cols, _tmp_table_count, __in_ms.ms_root, __in_ms.ms_pair_left_child, __in_ms.ms_pair_right_child, __in_ms.ms_pair_center_key_col, __in_ms.ms_pair_right_center_key_col, __in_ms.ms_pair_left_key_col, __in_ms.ms_pair_right_key_col, __in_ms.ms_pair_left_value_col, __in_ms.ms_pair_right_value_col, __in_ms.ms_pair_comparison, _in_ordinary_child, _in_ordinary_center_key_col, _in_ordinary_child_key_col, _tmp_ordinary_count, __in_ms.ms_equality_rows, _in_ret_rows, _in_ret_cols, _in_stage_ms, _tmp_stage_count);
	if (memcpy_verw_s(&ms->ms_retval, sizeof(ms->ms_retval), &_in_retval, sizeof(_in_retval))) {
		status = SGX_ERROR_UNEXPECTED;
		goto err;
	}
	if (_in_ret_rows) {
		if (memcpy_verw_s(_tmp_ret_rows, _len_ret_rows, _in_ret_rows, _len_ret_rows)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_ret_cols) {
		if (memcpy_verw_s(_tmp_ret_cols, _len_ret_cols, _in_ret_cols, _len_ret_cols)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}
	if (_in_stage_ms) {
		if (memcpy_verw_s(_tmp_stage_ms, _len_stage_ms, _in_stage_ms, _len_stage_ms)) {
			status = SGX_ERROR_UNEXPECTED;
			goto err;
		}
	}

err:
	if (_in_tables_flat) free(_in_tables_flat);
	if (_in_table_offsets) free(_in_table_offsets);
	if (_in_table_rows) free(_in_table_rows);
	if (_in_table_cols) free(_in_table_cols);
	if (_in_ordinary_child) free(_in_ordinary_child);
	if (_in_ordinary_center_key_col) free(_in_ordinary_center_key_col);
	if (_in_ordinary_child_key_col) free(_in_ordinary_child_key_col);
	if (_in_ret_rows) free(_in_ret_rows);
	if (_in_ret_cols) free(_in_ret_cols);
	if (_in_stage_ms) free(_in_stage_ms);
	return status;
}

SGX_EXTERNC const struct {
	size_t nr_ecall;
	struct {void* ecall_addr; uint8_t is_priv; uint8_t is_switchless;} ecall_table[11];
} g_ecall_table = {
	11,
	{
		{(void*)(uintptr_t)sgx_empty_ecall, 0, 0},
		{(void*)(uintptr_t)sgx_AcyclicJoinRun, 0, 0},
		{(void*)(uintptr_t)sgx_AcyclicJoinRunSummary, 0, 0},
		{(void*)(uintptr_t)sgx_AcyclicJoinRunProfile, 0, 0},
		{(void*)(uintptr_t)sgx_AcyclicJoinRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJCPRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJCPBaselineRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJCPSeqBaselineRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJDDRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJDDBaselineRunStageSummary, 0, 0},
		{(void*)(uintptr_t)sgx_POSEJDDSeqBaselineRunStageSummary, 0, 0},
	}
};

SGX_EXTERNC const struct {
	size_t nr_ocall;
	uint8_t entry_table[10][11];
} g_dyn_entry_table = {
	10,
	{
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
		{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, },
	}
};


sgx_status_t SGX_CDECL ocall_print(const char* s)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_s = s ? strlen(s) + 1 : 0;

	ms_ocall_print_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_print_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(s, _len_s);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (s != NULL) ? _len_s : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_print_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_print_t));
	ocalloc_size -= sizeof(ms_ocall_print_t);

	if (s != NULL) {
		if (memcpy_verw_s(&ms->ms_s, sizeof(const char*), &__tmp, sizeof(const char*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_s % sizeof(*s) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, s, _len_s)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_s);
		ocalloc_size -= _len_s;
	} else {
		ms->ms_s = NULL;
	}

	status = sgx_ocall(0, ms);

	if (status == SGX_SUCCESS) {
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL ocall_now_ms(double* out_ms)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_out_ms = sizeof(double);

	ms_ocall_now_ms_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_ocall_now_ms_t);
	void *__tmp = NULL;

	void *__tmp_out_ms = NULL;

	CHECK_ENCLAVE_POINTER(out_ms, _len_out_ms);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (out_ms != NULL) ? _len_out_ms : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_ocall_now_ms_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_ocall_now_ms_t));
	ocalloc_size -= sizeof(ms_ocall_now_ms_t);

	if (out_ms != NULL) {
		if (memcpy_verw_s(&ms->ms_out_ms, sizeof(double*), &__tmp, sizeof(double*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp_out_ms = __tmp;
		if (_len_out_ms % sizeof(*out_ms) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		memset_verw(__tmp_out_ms, 0, _len_out_ms);
		__tmp = (void *)((size_t)__tmp + _len_out_ms);
		ocalloc_size -= _len_out_ms;
	} else {
		ms->ms_out_ms = NULL;
	}

	status = sgx_ocall(1, ms);

	if (status == SGX_SUCCESS) {
		if (out_ms) {
			if (memcpy_s((void*)out_ms, _len_out_ms, __tmp_out_ms, _len_out_ms)) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_oc_cpuidex(int cpuinfo[4], int leaf, int subleaf)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_cpuinfo = 4 * sizeof(int);

	ms_sgx_oc_cpuidex_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_oc_cpuidex_t);
	void *__tmp = NULL;

	void *__tmp_cpuinfo = NULL;

	CHECK_ENCLAVE_POINTER(cpuinfo, _len_cpuinfo);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (cpuinfo != NULL) ? _len_cpuinfo : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_oc_cpuidex_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_oc_cpuidex_t));
	ocalloc_size -= sizeof(ms_sgx_oc_cpuidex_t);

	if (cpuinfo != NULL) {
		if (memcpy_verw_s(&ms->ms_cpuinfo, sizeof(int*), &__tmp, sizeof(int*))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp_cpuinfo = __tmp;
		if (_len_cpuinfo % sizeof(*cpuinfo) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		memset_verw(__tmp_cpuinfo, 0, _len_cpuinfo);
		__tmp = (void *)((size_t)__tmp + _len_cpuinfo);
		ocalloc_size -= _len_cpuinfo;
	} else {
		ms->ms_cpuinfo = NULL;
	}

	if (memcpy_verw_s(&ms->ms_leaf, sizeof(ms->ms_leaf), &leaf, sizeof(leaf))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	if (memcpy_verw_s(&ms->ms_subleaf, sizeof(ms->ms_subleaf), &subleaf, sizeof(subleaf))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(2, ms);

	if (status == SGX_SUCCESS) {
		if (cpuinfo) {
			if (memcpy_s((void*)cpuinfo, _len_cpuinfo, __tmp_cpuinfo, _len_cpuinfo)) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_wait_untrusted_event_ocall(int* retval, const void* self)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_wait_untrusted_event_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_wait_untrusted_event_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_wait_untrusted_event_ocall_t);

	if (memcpy_verw_s(&ms->ms_self, sizeof(ms->ms_self), &self, sizeof(self))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(3, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_set_untrusted_event_ocall(int* retval, const void* waiter)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_set_untrusted_event_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_set_untrusted_event_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_set_untrusted_event_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_set_untrusted_event_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_set_untrusted_event_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(4, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_setwait_untrusted_events_ocall(int* retval, const void* waiter, const void* self)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_sgx_thread_setwait_untrusted_events_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_setwait_untrusted_events_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_setwait_untrusted_events_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	if (memcpy_verw_s(&ms->ms_self, sizeof(ms->ms_self), &self, sizeof(self))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(5, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL sgx_thread_set_multiple_untrusted_events_ocall(int* retval, const void** waiters, size_t total)
{
	sgx_status_t status = SGX_SUCCESS;
	size_t _len_waiters = total * sizeof(void*);

	ms_sgx_thread_set_multiple_untrusted_events_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t);
	void *__tmp = NULL;


	CHECK_ENCLAVE_POINTER(waiters, _len_waiters);

	if (ADD_ASSIGN_OVERFLOW(ocalloc_size, (waiters != NULL) ? _len_waiters : 0))
		return SGX_ERROR_INVALID_PARAMETER;

	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_sgx_thread_set_multiple_untrusted_events_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t));
	ocalloc_size -= sizeof(ms_sgx_thread_set_multiple_untrusted_events_ocall_t);

	if (waiters != NULL) {
		if (memcpy_verw_s(&ms->ms_waiters, sizeof(const void**), &__tmp, sizeof(const void**))) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		if (_len_waiters % sizeof(*waiters) != 0) {
			sgx_ocfree();
			return SGX_ERROR_INVALID_PARAMETER;
		}
		if (memcpy_verw_s(__tmp, ocalloc_size, waiters, _len_waiters)) {
			sgx_ocfree();
			return SGX_ERROR_UNEXPECTED;
		}
		__tmp = (void *)((size_t)__tmp + _len_waiters);
		ocalloc_size -= _len_waiters;
	} else {
		ms->ms_waiters = NULL;
	}

	if (memcpy_verw_s(&ms->ms_total, sizeof(ms->ms_total), &total, sizeof(total))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(6, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL pthread_wait_timeout_ocall(int* retval, unsigned long long waiter, unsigned long long timeout)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_pthread_wait_timeout_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_pthread_wait_timeout_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_pthread_wait_timeout_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_pthread_wait_timeout_ocall_t));
	ocalloc_size -= sizeof(ms_pthread_wait_timeout_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	if (memcpy_verw_s(&ms->ms_timeout, sizeof(ms->ms_timeout), &timeout, sizeof(timeout))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(7, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL pthread_create_ocall(int* retval, unsigned long long self)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_pthread_create_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_pthread_create_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_pthread_create_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_pthread_create_ocall_t));
	ocalloc_size -= sizeof(ms_pthread_create_ocall_t);

	if (memcpy_verw_s(&ms->ms_self, sizeof(ms->ms_self), &self, sizeof(self))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(8, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

sgx_status_t SGX_CDECL pthread_wakeup_ocall(int* retval, unsigned long long waiter)
{
	sgx_status_t status = SGX_SUCCESS;

	ms_pthread_wakeup_ocall_t* ms = NULL;
	size_t ocalloc_size = sizeof(ms_pthread_wakeup_ocall_t);
	void *__tmp = NULL;


	__tmp = sgx_ocalloc(ocalloc_size);
	if (__tmp == NULL) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}
	ms = (ms_pthread_wakeup_ocall_t*)__tmp;
	__tmp = (void *)((size_t)__tmp + sizeof(ms_pthread_wakeup_ocall_t));
	ocalloc_size -= sizeof(ms_pthread_wakeup_ocall_t);

	if (memcpy_verw_s(&ms->ms_waiter, sizeof(ms->ms_waiter), &waiter, sizeof(waiter))) {
		sgx_ocfree();
		return SGX_ERROR_UNEXPECTED;
	}

	status = sgx_ocall(9, ms);

	if (status == SGX_SUCCESS) {
		if (retval) {
			if (memcpy_s((void*)retval, sizeof(*retval), &ms->ms_retval, sizeof(ms->ms_retval))) {
				sgx_ocfree();
				return SGX_ERROR_UNEXPECTED;
			}
		}
	}
	sgx_ocfree();
	return status;
}

