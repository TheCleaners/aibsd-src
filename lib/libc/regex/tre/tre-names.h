/*
 * TRE's external names inside libc get a private prefix, so that they
 * cannot clash with libtre's (agrep) in a program linked with both.
 */
#define	tre_ast_new_catenation	__libc_tre_ast_new_catenation
#define	tre_ast_new_iter	__libc_tre_ast_new_iter
#define	tre_ast_new_literal	__libc_tre_ast_new_literal
#define	tre_ast_new_node	__libc_tre_ast_new_node
#define	tre_ast_new_union	__libc_tre_ast_new_union
#define	tre_compile	__libc_tre_compile
#define	tre_config	__libc_tre_config
#define	tre_fill_pmatch	__libc_tre_fill_pmatch
#define	tre_free	__libc_tre_free
#define	tre_have_approx	__libc_tre_have_approx
#define	tre_have_backrefs	__libc_tre_have_backrefs
#define	tre_mem_alloc_impl	__libc_tre_mem_alloc_impl
#define	tre_mem_destroy	__libc_tre_mem_destroy
#define	tre_mem_new_impl	__libc_tre_mem_new_impl
#define	tre_parse	__libc_tre_parse
#define	tre_regcomp	__libc_tre_regcomp
#define	tre_regcompb	__libc_tre_regcompb
#define	tre_regexec	__libc_tre_regexec
#define	tre_regexecb	__libc_tre_regexecb
#define	tre_regfree	__libc_tre_regfree
#define	tre_regncomp	__libc_tre_regncomp
#define	tre_regncompb	__libc_tre_regncompb
#define	tre_regnexec	__libc_tre_regnexec
#define	tre_regnexecb	__libc_tre_regnexecb
#define	tre_reguexec	__libc_tre_reguexec
#define	tre_regwcomp	__libc_tre_regwcomp
#define	tre_regwexec	__libc_tre_regwexec
#define	tre_regwncomp	__libc_tre_regwncomp
#define	tre_regwnexec	__libc_tre_regwnexec
#define	tre_stack_destroy	__libc_tre_stack_destroy
#define	tre_stack_new	__libc_tre_stack_new
#define	tre_stack_num_items	__libc_tre_stack_num_items
#define	tre_stack_pop_int	__libc_tre_stack_pop_int
#define	tre_stack_pop_voidptr	__libc_tre_stack_pop_voidptr
#define	tre_stack_push_int	__libc_tre_stack_push_int
#define	tre_stack_push_voidptr	__libc_tre_stack_push_voidptr
#define	tre_tnfa_run_backtrack	__libc_tre_tnfa_run_backtrack
#define	tre_tnfa_run_parallel	__libc_tre_tnfa_run_parallel
#define	tre_version	__libc_tre_version
