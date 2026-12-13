/* The functions of the build with the name turbocov. */

#include "turbocov_internal.h"

#include "arginfo.h"

static bool tc_ensure_can_collect(void)
{
	if (tc_threads_refuse()) {
		return false;
	}

	if (*tc_off_reason) {
		zend_throw_exception_ex(tc_exception_ce, 0, "turbocov cannot collect coverage: %s", tc_off_reason);

		return false;
	}

	return true;
}

/* Without the setting no code has the probes that mark a branch. The result would be empty, and it would look valid. */
static bool tc_ensure_branches(void)
{
	if (tc_threads_refuse()) {
		return false;
	}

	if (!tc_ini_branches) {
		zend_throw_exception(tc_exception_ce, "turbocov cannot collect branches: turbocov.branches is 0", 0);

		return false;
	}

	return true;
}

/* {{{ void ensure_can_collect() */
PHP_NAMED_FUNCTION(tc_function_ensure_can_collect)
{
	ZEND_PARSE_PARAMETERS_NONE();

	tc_ensure_can_collect();
}
/* }}} */

/* {{{ void start() */
PHP_NAMED_FUNCTION(tc_function_start)
{
	ZEND_PARSE_PARAMETERS_NONE();

	if (!tc_ensure_can_collect()) {
		RETURN_THROWS();
	}

	if (!tc_active) {
		return;
	}

	tc_refs_rearm(&tc_strays);
	tc_collecting = true;
}
/* }}} */

/* Returns false when the caller must return: an exception waits, or there is nothing to give. */
static bool tc_end_collection(void)
{
	if (tc_threads_refuse()) {
		return false;
	}

	tc_collecting = false;

	/* The data has no lines of the other threads, and code that PHP compiled after their start has no probes. */
	if (tc_second_thread && tc_active) {
		tc_refs_rearm(&tc_hits);
		tc_waiting_reset();
		tc_dirty = false;
		tc_ensure_can_collect();

		return false;
	}

	return tc_active;
}

static void tc_add_branch(zval *branches, const tc_unit *unit, uint32_t number)
{
	const zend_string *name = unit->function->name;
	zval *functions = zend_hash_find(Z_ARRVAL_P(branches), unit->file->name);
	zval *numbers;
	zval created;
	zval covered;

	if (!functions) {
		array_init(&created);
		functions = zend_hash_add_new(Z_ARRVAL_P(branches), unit->file->name, &created);
	}

	numbers = zend_hash_str_find(Z_ARRVAL_P(functions), ZSTR_VAL(name), ZSTR_LEN(name));

	if (!numbers) {
		array_init(&created);
		numbers = zend_hash_str_add_new(Z_ARRVAL_P(functions), ZSTR_VAL(name), ZSTR_LEN(name), &created);
	}

	/* Two units can share one function: PHP compiled the same code two times. Thus the same number can come more than one time. */
	ZVAL_LONG(&covered, TC_COVERED);
	zend_hash_index_update(Z_ARRVAL_P(numbers), number, &covered);
}

/* Gives the lines, and the branches when the caller wants them, that ran since start(). Arms the probes again. */
static void tc_take_hits(zval *lines, zval *branches)
{
	zval covered;

	for (size_t i = 0; i < tc_waiting_count; i++) {
		zval empty;

		array_init(&empty);
		zend_hash_update(Z_ARRVAL_P(lines), tc_waiting[i]->name, &empty);
	}

	ZVAL_LONG(&covered, TC_COVERED);

	for (size_t i = 0; i < tc_hits.count; i++) {
		tc_unit *unit = tc_hits.refs[i].unit;
		tc_probe *probe = &unit->probes[tc_hits.refs[i].probe];
		zval *file_lines;

		if (probe->line && (file_lines = zend_hash_find(Z_ARRVAL_P(lines), unit->file->name))) {
			zend_hash_index_update(Z_ARRVAL_P(file_lines), probe->line, &covered);
		}

		if (branches && probe->branch && unit->function) {
			tc_add_branch(branches, unit, probe->branch - 1);
		}
	}

	tc_refs_rearm(&tc_hits);
	tc_waiting_reset();
	tc_dirty = false;
}

/* {{{ array stop() */
PHP_NAMED_FUNCTION(tc_function_stop)
{
	ZEND_PARSE_PARAMETERS_NONE();

	if (!tc_end_collection()) {
		if (EG(exception)) {
			RETURN_THROWS();
		}

		array_init(return_value);

		return;
	}

	array_init(return_value);
	tc_take_hits(return_value, NULL);
}
/* }}} */

/* {{{ array stop_with_branches() */
PHP_NAMED_FUNCTION(tc_function_stop_with_branches)
{
	zval lines;
	zval branches;

	ZEND_PARSE_PARAMETERS_NONE();

	/* The collection stays on, so stop() can still give the lines. */
	if (!tc_ensure_branches()) {
		RETURN_THROWS();
	}

	if (!tc_end_collection() && EG(exception)) {
		RETURN_THROWS();
	}

	array_init(&lines);
	array_init(&branches);

	if (tc_active && !EG(exception)) {
		tc_take_hits(&lines, &branches);
	}

	array_init(return_value);
	add_assoc_zval(return_value, "lines", &lines);
	add_assoc_zval(return_value, "branches", &branches);
}
/* }}} */

/* {{{ array get_executable_lines(array $files) */
PHP_NAMED_FUNCTION(tc_function_get_executable_lines)
{
	HashTable *files;
	zval *entry;
	zval *known;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(files)
	ZEND_PARSE_PARAMETERS_END();

	if (tc_threads_refuse()) {
		RETURN_THROWS();
	}

	array_init(return_value);

	if (!tc_active) {
		return;
	}

	tc_process_unseen_code();

	ZEND_HASH_FOREACH_VAL(files, entry) {
		if (Z_TYPE_P(entry) == IS_STRING && (known = zend_hash_find(&tc_files, Z_STR_P(entry))) && Z_PTR_P(known)) {
			tc_file *file = Z_PTR_P(known);
			zval lines;

			ZVAL_ARR(&lines, zend_array_dup(&file->lines));
			zend_hash_update(Z_ARRVAL_P(return_value), file->name, &lines);
		}
	} ZEND_HASH_FOREACH_END();
}
/* }}} */

/* {{{ array get_executable_branches(array $files) */
PHP_NAMED_FUNCTION(tc_function_get_executable_branches)
{
	HashTable *files;
	zval *entry;
	zval *known;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(files)
	ZEND_PARSE_PARAMETERS_END();

	if (!tc_ensure_branches()) {
		RETURN_THROWS();
	}

	array_init(return_value);

	if (!tc_active) {
		return;
	}

	tc_process_unseen_code();

	ZEND_HASH_FOREACH_VAL(files, entry) {
		if (Z_TYPE_P(entry) == IS_STRING && (known = zend_hash_find(&tc_files, Z_STR_P(entry))) && Z_PTR_P(known)) {
			tc_file *file = Z_PTR_P(known);
			tc_function *function;
			zval functions;

			array_init(&functions);

			ZEND_HASH_MAP_FOREACH_PTR(&file->functions, function) {
				zval ranges;

				array_init_size(&ranges, function->count);

				for (uint32_t i = 0; i < function->count; i++) {
					zval range;

					array_init_size(&range, 2);
					add_next_index_long(&range, function->lines[2 * i]);
					add_next_index_long(&range, function->lines[2 * i + 1]);
					add_next_index_zval(&ranges, &range);
				}

				zend_hash_str_update(Z_ARRVAL(functions), ZSTR_VAL(function->name), ZSTR_LEN(function->name), &ranges);
			} ZEND_HASH_FOREACH_END();

			zend_hash_update(Z_ARRVAL_P(return_value), file->name, &functions);
		}
	} ZEND_HASH_FOREACH_END();
}
/* }}} */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(tc_arginfo_get_executable_lines, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, files, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

const zend_function_entry tc_functions[] = {
	ZEND_NS_FENTRY(TURBOCOV_NAME, ensure_can_collect, tc_function_ensure_can_collect, tc_arginfo_void, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, start, tc_function_start, tc_arginfo_void, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, stop, tc_function_stop, tc_arginfo_array, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, stop_with_branches, tc_function_stop_with_branches, tc_arginfo_array, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, get_executable_lines, tc_function_get_executable_lines, tc_arginfo_get_executable_lines, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, get_executable_branches, tc_function_get_executable_branches, tc_arginfo_get_executable_lines, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, get_status, tc_function_get_status, tc_arginfo_array, 0)
	ZEND_NS_FENTRY(TURBOCOV_NAME, get_debug_info, tc_function_get_debug_info, tc_arginfo_get_debug_info, 0)
	PHP_FE_END
};
