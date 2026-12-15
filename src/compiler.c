#include "turbocov_internal.h"

int tc_slot = -1;
bool tc_installed;
HashTable tc_files;
HashTable tc_units;
zend_ulong tc_stat_probes;
zend_ulong tc_stat_jump_table_files;

static zend_ulong tc_ignored_opcodes[256 / ZEND_BITSET_ELM_SIZE];

/* Opcode => the operand (1 or 2) that makes the opcode a consumer when it is a temporary value, or 0. */
static uint8_t tc_consumer_operand[256];

/* The number of entries of the function table and of the class table that have their probes. Later entries are new code. */
static uint32_t tc_seen_functions;
static uint32_t tc_seen_classes;

static zend_op_array *(*tc_orig_compile_file)(zend_file_handle *file_handle, int type);
static zend_op_array *(*tc_orig_compile_string)(zend_string *source_string, const char *filename, zend_compile_position position);

void tc_fill_ignored_opcodes(void)
{
	/*
	 * The list of PCOV without VERIFY_RETURN_TYPE, FAST_CALL and DECLARE_ANON_CLASS. These three can throw or jump away
	 * before the next opcode of their line runs. Their line always has one more opcode, thus the executable lines are the same as in PCOV.
	 */
	static const uint8_t ignored[] = {
		ZEND_NOP, ZEND_OP_DATA, ZEND_FE_FREE, ZEND_FREE, ZEND_ASSERT_CHECK,
		ZEND_RECV, ZEND_RECV_INIT, ZEND_RECV_VARIADIC, ZEND_SEND_VAL, ZEND_SEND_VAR_EX, ZEND_SEND_REF,
		ZEND_SEND_UNPACK, ZEND_DECLARE_CONST, ZEND_DECLARE_CLASS, ZEND_DECLARE_CLASS_DELAYED,
		ZEND_DECLARE_FUNCTION, ZEND_FAST_RET, ZEND_TICKS,
		ZEND_EXT_STMT, ZEND_EXT_FCALL_BEGIN, ZEND_EXT_FCALL_END, ZEND_EXT_NOP, ZEND_BIND_GLOBAL,
	};

	/*
	 * These opcodes only use the value of the expression that PHP compiled before them. Their own token has no operand after that expression.
	 * An opcode with an operand after the expression must stay out: IS_SMALLER has its operands in reverse order for ">", FE_FETCH has "as $value".
	 * MUL, the bitwise opcodes and the equality opcodes must stay out too: PHP swaps their operands when the first one is a temporary value
	 * and the second one is a variable. Then "(expression) === $variable" looks the same as "$variable === (expression)".
	 */
	static const uint8_t first_operand[] = {
		ZEND_JMPZ, ZEND_JMPNZ, ZEND_JMPZ_EX, ZEND_JMPNZ_EX, ZEND_JMP_SET, ZEND_COALESCE, ZEND_JMP_NULL,
		ZEND_BW_NOT, ZEND_CAST, ZEND_QM_ASSIGN, ZEND_ECHO, ZEND_STRLEN, ZEND_COUNT,
#if PHP_VERSION_ID >= 80500
		/* Before PHP 8.5 the compiler also makes BOOL from "X == true" and BOOL_NOT from "X == false", where the token is after the expression. */
		ZEND_BOOL, ZEND_BOOL_NOT,
#endif
		ZEND_VERIFY_RETURN_TYPE, ZEND_RETURN, ZEND_RETURN_BY_REF, ZEND_GENERATOR_RETURN,
		ZEND_INIT_ARRAY, ZEND_ADD_ARRAY_ELEMENT, ZEND_ADD_ARRAY_UNPACK, ZEND_FETCH_LIST_R,
		ZEND_SEND_VAL_EX, ZEND_SEND_VAR_NO_REF, ZEND_SEND_VAR_NO_REF_EX,
	};
	static const uint8_t second_operand[] = {
		ZEND_ADD, ZEND_SUB, ZEND_DIV, ZEND_MOD, ZEND_SL, ZEND_SR, ZEND_CONCAT, ZEND_POW,
		ZEND_INIT_DYNAMIC_CALL, ZEND_INIT_METHOD_CALL, ZEND_INIT_STATIC_METHOD_CALL,
	};

	for (size_t i = 0; i < sizeof(ignored); i++) {
		zend_bitset_incl(tc_ignored_opcodes, ignored[i]);
	}

	for (size_t i = 0; i < sizeof(first_operand); i++) {
		tc_consumer_operand[first_operand[i]] = 1;
	}

	for (size_t i = 0; i < sizeof(second_operand); i++) {
		tc_consumer_operand[second_operand[i]] = 2;
	}
}

static void tc_functions_dtor(zval *zv);

/* Returns the record of a whitelisted file, or NULL. */
static tc_file *tc_file_for(zend_string *filename)
{
	zval *known;
	zval entry;
	tc_file *file = NULL;

	if (!filename) {
		return NULL;
	}

	known = zend_hash_find(&tc_files, filename);

	if (known) {
		return Z_PTR_P(known);
	}

	if (tc_paths_select(filename)) {
		file = pecalloc(1, sizeof(tc_file), 1);
		file->name = zend_string_copy(filename);
		zend_hash_init(&file->lines, 64, NULL, NULL, 1);
		zend_hash_init(&file->functions, 8, NULL, tc_functions_dtor, 1);
		zend_hash_init(&file->shapes, 8, NULL, NULL, 1);
	}

	/* zend_hash_add_ptr() does not accept NULL, which is the value for a file that is not selected. */
	ZVAL_PTR(&entry, file);
	zend_hash_add(&tc_files, filename, &entry);

	return file;
}

static void tc_files_dtor(zval *zv)
{
	tc_file *file = Z_PTR_P(zv);

	if (file) {
		zend_string_release(file->name);
		zend_hash_destroy(&file->lines);
		zend_hash_destroy(&file->shapes);
		zend_hash_destroy(&file->functions);
		pefree(file, 1);
	}
}

static void tc_functions_dtor(zval *zv)
{
	tc_function *function = Z_PTR_P(zv);

	zend_string_release_ex(function->name, 1);
	pefree(function->lines, 1);
	pefree(function, 1);
}

/*
 * The name of a function in the report of branches: "Class::method", the name of the function or of the closure, or "{main}".
 * The name of an anonymous class has a part after a NUL byte: the file, the line and a counter that is different in each process.
 * The name stops before that part. A closure in a method of such a class has the name of the class in its own name,
 * "{closure:class@anonymous<that part>::method():12}". Its name continues after that part.
 */
static zend_string *tc_function_name(const zend_op_array *op_array, const tc_function *parent, uint32_t copy)
{
	const char *scope = op_array->scope ? ZSTR_VAL(op_array->scope->name) : "";
	const char *name = op_array->function_name ? ZSTR_VAL(op_array->function_name) : "{main}";
	const char *end = op_array->function_name ? name + ZSTR_LEN(op_array->function_name) : name + strlen(name);
	const char *method = NULL;
	char number[16] = "";
	zend_string *result;
	size_t length;

	if (copy > 1) {
		snprintf(number, sizeof(number), "#%u", copy);
	}

#if PHP_VERSION_ID < 80400
	/* PHP 8.3 calls every closure "{closure}". Use the enclosing function and start line as PHP 8.4 does.
	 * Otherwise even nested closures can have both the same name and the same branch lines. */
	if (op_array->fn_flags & ZEND_ACC_CLOSURE) {
		const zend_string *context = parent ? parent->first->name : op_array->filename;
		const char *parens = parent && ZSTR_VAL(context)[0] != '{' ? "()" : "";
		char suffix[32];

		snprintf(suffix, sizeof(suffix), "%s:%u}%s", parens, op_array->line_start, number);
		length = sizeof("{closure:") - 1 + ZSTR_LEN(context) + strlen(suffix);
		result = zend_string_alloc(length, 1);
		snprintf(ZSTR_VAL(result), length + 1, "{closure:%s%s", ZSTR_VAL(context), suffix);

		return result;
	}
#endif

	if (name + strlen(name) < end) {
		method = zend_memnstr(name + strlen(name) + 1, "::", 2, end);
	}

	if (!method) {
		method = "";
	}

	length = strlen(scope) + (*scope ? 2 : 0) + strlen(name) + strlen(method) + strlen(number);
	result = zend_string_alloc(length, 1);
	snprintf(ZSTR_VAL(result), length + 1, "%s%s%s%s%s", scope, *scope ? "::" : "", name, method, number);

	return result;
}

/*
 * Gives the branches of an op array to its file. This function takes the array of lines.
 * PHP can compile the same code more than one time, for example a file that a script includes two times. Such code keeps one set of branches.
 * Two functions of one file can have the same name: closures on one line, methods of anonymous classes. The later one gets a number.
 * The table of shapes finds the function in one step. A script can pass thousands of different codes to one eval(), and each is a "{main}" of one file.
 */
static tc_function *tc_function_for(tc_file *file, const zend_op_array *op_array, const tc_function *parent, uint32_t count, uint32_t *lines)
{
	size_t size = 2 * (size_t) count * sizeof(uint32_t);
	zend_string *name = tc_function_name(op_array, parent, 1);
	zend_ulong shape = zend_string_hash_val(name) ^ zend_hash_func((const char *) lines, size);
	tc_function *same_key = zend_hash_index_find_ptr(&file->shapes, shape);
	tc_function *first;
	tc_function *function;

	for (function = same_key; function; function = function->next) {
		if (function->count == count && memcmp(function->lines, lines, size) == 0 && zend_string_equals(function->first->name, name)) {
			zend_string_release_ex(name, 1);
			pefree(lines, 1);

			return function;
		}
	}

	function = pecalloc(1, sizeof(tc_function), 1);
	function->count = count;
	function->lines = lines;
	function->next = same_key;

	first = zend_hash_find_ptr(&file->functions, name);

	if (first) {
		function->first = first;
		function->name = tc_function_name(op_array, parent, ++first->copies);
		zend_string_release_ex(name, 1);
	} else {
		function->first = function;
		function->copies = 1;
		function->name = name;
	}

	zend_hash_add_ptr(&file->functions, function->name, function);
	zend_hash_index_update_ptr(&file->shapes, shape, function);

	return function;
}

/*
 * PHP gives an opcode that only uses the value of an expression the line of the last operand of that expression.
 * The jumps that skip this operand go to that opcode. Example: the JMPZ of "if ($a\n || $b)" has the line of $b, and it runs also when $a is true.
 * Such opcodes get no probe in the block after the operand. The operand has its own probe, and it always runs before control falls into that block.
 * This function returns the line of the operand: the last line of the block before, when that block continues in this block.
 */
static uint32_t tc_operand_line(const zend_cfg *cfg, int number, uint32_t last_line)
{
	const zend_basic_block *block = &cfg->blocks[number];

	if (last_line == 0 || (block->flags & (ZEND_BB_START | ZEND_BB_RECV_ENTRY | ZEND_BB_CATCH | ZEND_BB_FINALLY | ZEND_BB_FINALLY_END))) {
		return 0;
	}

	/* The type of successors_count is int before PHP 8.6 and uint32_t since PHP 8.6. */
	for (uint32_t i = 0; i < (uint32_t) (block - 1)->successors_count; i++) {
		if ((block - 1)->successors[i] == number) {
			return last_line;
		}
	}

	return 0;
}

static bool tc_sends_argument(uint8_t opcode)
{
	switch (opcode) {
		case ZEND_SEND_VAL:
		case ZEND_SEND_VAL_EX:
		case ZEND_SEND_VAR:
		case ZEND_SEND_VAR_EX:
		case ZEND_SEND_REF:
		case ZEND_SEND_VAR_NO_REF:
		case ZEND_SEND_VAR_NO_REF_EX:
		case ZEND_SEND_FUNC_ARG:
		case ZEND_SEND_UNPACK:
		case ZEND_SEND_ARRAY:
		case ZEND_SEND_USER:
			return true;
		default:
			return false;
	}
}

/* Checks the opcodes from the given one to the next opcode of a different line. */
static bool tc_line_has_only_consumers(const zend_op *opline, const zend_op *end)
{
	uint32_t line = opline->lineno;
	bool open_result = false;

	for (; opline < end; opline++) {
		uint8_t type;

		if (zend_bitset_in(tc_ignored_opcodes, opline->opcode)) {
			/* An ignored opcode with such an operand shows that the line has one more operand, for example a variable that is an argument. */
			if (opline->lineno == line && ((opline->op1_type | opline->op2_type) & (IS_CONST | IS_CV))) {
				return false;
			}

			open_result = false;

			continue;
		}

		if (opline->lineno != line) {
			break;
		}

		if (opline->opcode == ZEND_JMP) {
			/* A value that waits for its consumer shows that this jump is inside an expression. Thus it is not a "break" or a "continue". */
			if (!open_result) {
				return false;
			}

			open_result = false;

			continue;
		}

		type = tc_consumer_operand[opline->opcode] == 1 ? opline->op1_type : (tc_consumer_operand[opline->opcode] == 2 ? opline->op2_type : 0);

		if (!(type & (IS_TMP_VAR | IS_VAR))) {
			return false;
		}

		/* A variable as the next argument is after the expression, and PHP can give its opcode the line of the first argument. */
		if (tc_sends_argument(opline->opcode) && opline + 1 < end && tc_sends_argument((opline + 1)->opcode) && (opline + 1)->op1_type == IS_CV) {
			return false;
		}

		open_result = (opline->result_type & (IS_TMP_VAR | IS_VAR)) != 0;
	}

	return true;
}

static tc_unit *tc_install_probes(zend_op_array *op_array, tc_file *file, const tc_function *parent)
{
	zend_arena *arena = zend_arena_create(64 * 1024);
	zend_cfg cfg;
	zend_op *limit = op_array->opcodes + op_array->last;
	tc_unit *unit = pecalloc(1, sizeof(tc_unit), 1);
	uint32_t last_line = 0;
	uint32_t *branch_lines = NULL;
	uint32_t branches = 0;
	zval uncovered;

	ZVAL_LONG(&uncovered, TC_UNCOVERED);

	unit->opcodes = op_array->opcodes;
	unit->file = file;
	unit->last = op_array->last;
	unit->shared = op_array->refcount == NULL;
	unit->index = pecalloc(op_array->last, sizeof(uint32_t), 1);
	unit->probes = pecalloc(op_array->last, sizeof(tc_probe), 1);

	memset(&cfg, 0, sizeof(zend_cfg));
	zend_build_cfg(&arena, op_array, 0, &cfg);

	if (tc_ini_branches) {
		branch_lines = pecalloc(2 * (size_t) cfg.blocks_count + 2, sizeof(uint32_t), 1);
	}

	/* The type of blocks_count is int before PHP 8.6 and uint32_t since PHP 8.6. */
	for (uint32_t i = 0; i < (uint32_t) cfg.blocks_count; i++) {
		zend_basic_block *block = &cfg.blocks[i];
		zend_op *opline = op_array->opcodes + block->start;
		zend_op *end = opline + block->len;
		bool block_entry = true;
		uint32_t probed_line = 0;
		uint32_t operand_line;
		bool consumers = false;
		zend_op *entry = NULL;   /* the first opcode that runs each time the block runs */
		tc_probe *marker = NULL; /* the probe that tells that the block ran */
		uint32_t first_line = 0;
		uint32_t final_line = 0;

		/* PCOV does not report unreachable code, and such code cannot run. */
		if (!(block->flags & ZEND_BB_REACHABLE)) {
			last_line = 0;

			continue;
		}

		operand_line = tc_operand_line(&cfg, i, last_line);
		last_line = 0;

		for (; opline < end; opline++) {
			if (!entry && opline->opcode != ZEND_RECV && opline->opcode != ZEND_RECV_INIT && opline->opcode != ZEND_RECV_VARIADIC) {
				entry = opline;
			}

			if (zend_bitset_in(tc_ignored_opcodes, opline->opcode)) {
				/* A call that passes N arguments starts after the Nth RECV opcode. */
				if (opline->opcode == ZEND_RECV || opline->opcode == ZEND_RECV_INIT || opline->opcode == ZEND_RECV_VARIADIC) {
					block_entry = true;
				}

				if ((opline->op1_type | opline->op2_type) & (IS_CONST | IS_CV)) {
					operand_line = 0;
				}

				continue;
			}

			zend_hash_index_add(&file->lines, opline->lineno, &uncovered);
			last_line = opline->lineno;

			if (first_line == 0 || opline->lineno < first_line) {
				first_line = opline->lineno;
			}

			if (opline->lineno > final_line) {
				final_line = opline->lineno;
			}

			if (block_entry || opline->lineno != probed_line) {
				consumers = opline->lineno == operand_line && tc_line_has_only_consumers(opline, end);
			}

			/*
			 * A variable or a constant can be an operand on the operand line, and an opcode of a different line can use it.
			 * After such an opcode, the line of a consumer can be the line of that operand.
			 */
			if (!consumers && ((opline->op1_type | opline->op2_type) & (IS_CONST | IS_CV))) {
				operand_line = 0;
			}

			if (consumers) {
				block_entry = false;
				probed_line = opline->lineno;
			} else if (block_entry || opline->lineno != probed_line) {
				tc_probe *probe = &unit->probes[unit->count];

				probe->handler = opline->handler;
				probe->opnum = (uint32_t) (opline - op_array->opcodes);
				probe->line = opline->lineno;
				probe->state = TC_ARMED;

				unit->index[probe->opnum] = ++unit->count;
				opline->handler = tc_probe_label;

				block_entry = false;
				probed_line = opline->lineno;
				tc_stat_probes++;

				if (!marker) {
					marker = probe;
				}
			}

			/* PCOV does not count the constructor call of a "new" expression as executable. */
			if (opline->opcode == ZEND_NEW && opline + 1 < end && (opline + 1)->opcode == ZEND_DO_FCALL) {
				opline++;
			}
		}

		/*
		 * A branch is a block that can run. The first probe of the block tells that it ran.
		 * A block that has no probe for a line gets a probe that only marks the branch.
		 */
		if (branch_lines) {
			if (!marker && entry && unit->index[entry - op_array->opcodes] == 0) {
				marker = &unit->probes[unit->count];
				marker->handler = entry->handler;
				marker->opnum = (uint32_t) (entry - op_array->opcodes);
				marker->line = 0;
				marker->state = TC_ARMED;

				unit->index[marker->opnum] = ++unit->count;
				entry->handler = tc_probe_label;
			}

			if (marker) {
				marker->branch = ++branches;
				branch_lines[2 * branches - 2] = first_line ? first_line : entry->lineno;
				branch_lines[2 * branches - 1] = final_line ? final_line : entry->lineno;
			}
		}

		if (block == cfg.blocks && opline == limit) {
			break;
		}
	}

	zend_arena_destroy(arena);

	if (branches > 0) {
		unit->function = tc_function_for(file, op_array, parent, branches, branch_lines);
	} else if (branch_lines) {
		pefree(branch_lines, 1);
	}

	return unit;
}

/*
 * pass_two() gave every opcode the ZEND_USER_OPCODE handler, because all user opcode handlers are registered.
 * This function runs while no handler is registered, thus zend_vm_set_opcode_handler() restores the real handlers.
 */
static void tc_process_op_array_in(zend_op_array *op_array, const tc_function *parent)
{
	tc_file *file;
	tc_unit *unit = NULL;

	if (!ZEND_USER_CODE(op_array->type) || !op_array->opcodes || !(op_array->fn_flags & ZEND_ACC_DONE_PASS_TWO)) {
		return;
	}

	if (op_array->reserved[tc_slot]) {
		return;
	}

	file = tc_file_for(op_array->filename);

	if (file) {
		unit = zend_hash_index_find_ptr(&tc_units, (zend_ulong) (uintptr_t) op_array->opcodes);
	}

	if (!unit) {
		for (uint32_t i = 0; i < op_array->last; i++) {
			zend_vm_set_opcode_handler(&op_array->opcodes[i]);
		}

		if (file && !(op_array->fn_flags & ZEND_ACC_ABSTRACT)) {
			unit = tc_install_probes(op_array, file, parent);
			zend_hash_index_add_ptr(&tc_units, (zend_ulong) (uintptr_t) op_array->opcodes, unit);
		}
	}

	op_array->reserved[tc_slot] = unit ? (void *) unit : TC_NO_PROBES;

	for (uint32_t i = 0; i < op_array->num_dynamic_func_defs; i++) {
		tc_process_op_array_in(op_array->dynamic_func_defs[i], unit && op_array->function_name ? unit->function : NULL);
	}

	tc_process_op_array_closures(op_array);
}

void tc_process_op_array(zend_op_array *op_array)
{
	tc_process_op_array_in(op_array, NULL);
}

/*
 * PHP 8.6 compiles the closure of a partial function application at run time, and the compile hooks do not see it.
 * pass_two() gave each of its opcodes the ZEND_USER_OPCODE handler, thus its first opcode comes to the probe callback.
 */
bool tc_adopt_op_array(zend_op_array *op_array, const zend_op *opline)
{
	/* After a second thread started, the owner thread comes here for each opcode of new code. This read keeps the lock off that path. */
	if (!tc_active || tc_second_thread || opline < op_array->opcodes || opline >= op_array->opcodes + op_array->last) {
		return false;
	}

	tc_threads_lock();

	if (tc_second_thread) {
		tc_threads_unlock();

		return false;
	}

	tc_unregister_handlers();
	tc_process_op_array(op_array);
	tc_register_handlers();
	tc_threads_unlock();

	return true;
}

static void tc_process_class(zend_class_entry *ce)
{
	zend_function *function;

	if (ce->type != ZEND_USER_CLASS) {
		return;
	}

	ZEND_HASH_MAP_FOREACH_PTR(&ce->function_table, function) {
		if (function->type == ZEND_USER_FUNCTION) {
			tc_process_op_array(&function->op_array);
		}
	} ZEND_HASH_FOREACH_END();

#if PHP_VERSION_ID >= 80400
	if (ce->num_hooked_props > 0) {
		zend_property_info *property;

		ZEND_HASH_MAP_FOREACH_PTR(&ce->properties_info, property) {
			if (!property->hooks) {
				continue;
			}

			for (uint32_t i = 0; i < ZEND_PROPERTY_HOOK_COUNT; i++) {
				if (property->hooks[i] && property->hooks[i]->type == ZEND_USER_FUNCTION) {
					tc_process_op_array(&property->hooks[i]->op_array);
				}
			}
		} ZEND_HASH_FOREACH_END();
	}
#endif

	tc_process_class_closures(ce);
}

static void tc_after_compile(zend_op_array *main_op_array, uint32_t first_function, uint32_t first_class)
{
	zend_function *function;
	zend_class_entry *ce;

	if (!tc_active || !tc_thread_is_owner()) {
		return;
	}

	tc_seen_functions = CG(function_table)->nNumUsed;
	tc_seen_classes = CG(class_table)->nNumUsed;

	tc_threads_lock();

	/* A different thread can run an opcode that has the ZEND_USER_OPCODE handler. The table must stay complete for it. */
	if (tc_second_thread) {
		tc_threads_unlock();

		return;
	}

	tc_unregister_handlers();

	if (main_op_array) {
		tc_process_op_array(main_op_array);
	}

	ZEND_HASH_MAP_FOREACH_PTR_FROM(CG(function_table), function, first_function) {
		if (function->type == ZEND_USER_FUNCTION) {
			tc_process_op_array(&function->op_array);
		}
	} ZEND_HASH_FOREACH_END();

	ZEND_HASH_MAP_FOREACH_PTR_FROM(CG(class_table), ce, first_class) {
		tc_process_class(ce);
	} ZEND_HASH_FOREACH_END();

	tc_register_handlers();
	tc_threads_unlock();

	if (main_op_array) {
		tc_record_skipped_return(main_op_array);
	}
}

/*
 * PHP can compile code that does not pass the compile hooks: opcache_compile_file() calls the compiler of OPcache directly.
 * The functions and the classes of such code are in the tables of the engine, after the entries that have their probes.
 * This function gives them their probes, so a report knows the code before it runs. Xdebug reads the tables the same way.
 */
void tc_process_unseen_code(void)
{
	uint32_t functions;
	uint32_t classes;

	if (!tc_active || !tc_thread_is_owner()) {
		return;
	}

	functions = CG(function_table)->nNumUsed;
	classes = CG(class_table)->nNumUsed;

	if (tc_seen_functions != functions || tc_seen_classes != classes) {
		tc_after_compile(NULL, MIN(tc_seen_functions, functions), MIN(tc_seen_classes, classes));
	}
}

/*
 * A file that is not selected can keep its jump tables, so its switch and match statements run at full speed.
 * The decision must be made before PHP compiles the file. The name of the compiled file is the resolved path.
 * If the path cannot be resolved, the file has no jump tables: a wrong "not selected" loses lines of the report.
 */
static bool tc_can_keep_jump_tables(zend_file_handle *file_handle)
{
	zend_string *resolved;
	bool selected;

	if (!tc_active || !tc_thread_is_owner()) {
		return false;
	}

	if (file_handle->opened_path) {
		return !tc_paths_select(file_handle->opened_path);
	}

	if (!file_handle->filename) {
		return false;
	}

	resolved = zend_resolve_path(file_handle->filename);

	if (!resolved) {
		return false;
	}

	selected = tc_paths_select(resolved);
	zend_string_release(resolved);

	return !selected;
}

static zend_op_array *tc_compile_file(zend_file_handle *file_handle, int type)
{
	uint32_t first_function;
	uint32_t first_class;
	uint32_t compiler_options = CG(compiler_options);
	zend_op_array *op_array;

	tc_process_unseen_code();
	first_function = CG(function_table)->nNumUsed;
	first_class = CG(class_table)->nNumUsed;

	if (tc_can_keep_jump_tables(file_handle)) {
		CG(compiler_options) &= ~ZEND_COMPILE_NO_JUMPTABLES;
		tc_stat_jump_table_files++;
	}

	op_array = tc_orig_compile_file(file_handle, type);
	CG(compiler_options) = compiler_options;

	tc_after_compile(op_array, first_function, first_class);

	return op_array;
}

static zend_op_array *tc_compile_string(zend_string *source_string, const char *filename, zend_compile_position position)
{
	uint32_t first_function;
	uint32_t first_class;
	zend_op_array *op_array;

	tc_process_unseen_code();
	first_function = CG(function_table)->nNumUsed;
	first_class = CG(class_table)->nNumUsed;
	op_array = tc_orig_compile_string(source_string, filename, position);

	tc_after_compile(op_array, first_function, first_class);

	return op_array;
}

/* A unit with recorded hits stays until the next clear, because collect needs its lines. */
static void tc_unit_retire(tc_unit *unit)
{
	unit->opcodes = NULL;

	if (unit->pending == 0) {
		tc_unit_free(unit);
	}
}

/*
 * The engine calls this function one time for each opcode array, after it freed the opcodes. Only the address is still valid.
 * The op array that comes here is the last copy. It can be a copy that has no unit in its slot:
 * a closure object that adopted the code gets the unit, and the op array that the closure came from does not.
 * Thus the address finds the unit, and not the slot.
 */
void tc_op_array_dtor(zend_op_array *op_array)
{
	zend_ulong key = (zend_ulong) (uintptr_t) op_array->opcodes;
	tc_unit *unit;

	/* ext-parallel destroys its copies of the op arrays on its threads. The table belongs to the owner thread. */
	if (!tc_installed || !tc_thread_is_owner()) {
		return;
	}

	unit = zend_hash_index_find_ptr(&tc_units, key);

	if (unit) {
		zend_hash_index_del(&tc_units, key);
		tc_unit_retire(unit);
	}
}

/*
 * The engine does not call the destructor for each op array: at the end of a request it can discard the memory of all of them at once.
 * This function runs after that. The opcodes of each unit that is still in the table are gone.
 * Code in the shared memory of OPcache is the exception. It stays, and its slot keeps the unit.
 */
void tc_units_purge(void)
{
	tc_unit *unit;

	ZEND_HASH_FOREACH_PTR(&tc_units, unit) {
		if (!unit->shared) {
			tc_unit_retire(unit);
		}
	} ZEND_HASH_FOREACH_END();

	zend_hash_clean(&tc_units);
}

/*
 * This function runs at the first request and not in MINIT.
 * Thus the hooks wrap the hooks of the extensions that started before, and code that OPcache preloads keeps its handlers.
 */
void tc_install(void)
{
	zend_op probe_op;

	zend_hash_init(&tc_units, 256, NULL, NULL, 1);
	tc_register_handlers();

	/* While the handlers are registered, every opcode gets the ZEND_USER_OPCODE handler. This is the value that a probe needs. */
	memset(&probe_op, 0, sizeof(zend_op));
	probe_op.opcode = ZEND_NOP;
	zend_vm_set_opcode_handler(&probe_op);
	tc_probe_label = probe_op.handler;

	tc_orig_compile_file = zend_compile_file;
	zend_compile_file = tc_compile_file;
	tc_orig_compile_string = zend_compile_string;
	zend_compile_string = tc_compile_string;
	tc_installed = true;
}

void tc_compiler_activate(void)
{
	zend_hash_init(&tc_files, 256, NULL, tc_files_dtor, 1);
	tc_seen_functions = CG(function_table)->nNumUsed;
	tc_seen_classes = CG(class_table)->nNumUsed;

	/*
	 * A switch with a jump table does not run the comparison of each case. PCOV turns jump tables off too.
	 * tc_compile_file() turns them on again for a file that is not selected.
	 */
	CG(compiler_options) |= ZEND_COMPILE_NO_JUMPTABLES;
}

/* The table of units stays: the engine destroys the op arrays after this point, and their destructor needs the table. */
void tc_compiler_deactivate(void)
{
	zend_hash_destroy(&tc_files);
}

void tc_uninstall(void)
{
	tc_unregister_handlers();
	zend_hash_destroy(&tc_units);
	tc_installed = false;
}
