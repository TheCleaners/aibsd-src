.include <bsd.own.mk>

TESTSDIR=	${TESTSBASE}/lib/libc/stdbit

# The per-function tests call the library functions, not the builtins.
CFLAGS+=	-fno-builtin

TESTS_C+=	t_stdbit
TESTS_C+=	t_stdc_bit_ceil
TESTS_C+=	t_stdc_bit_floor
TESTS_C+=	t_stdc_bit_width
TESTS_C+=	t_stdc_count_ones
TESTS_C+=	t_stdc_count_zeros
TESTS_C+=	t_stdc_first_leading_one
TESTS_C+=	t_stdc_first_leading_zero
TESTS_C+=	t_stdc_first_trailing_one
TESTS_C+=	t_stdc_first_trailing_zero
TESTS_C+=	t_stdc_has_single_bit
TESTS_C+=	t_stdc_leading_ones
TESTS_C+=	t_stdc_leading_zeros
TESTS_C+=	t_stdc_trailing_ones
TESTS_C+=	t_stdc_trailing_zeros

.include <bsd.test.mk>
