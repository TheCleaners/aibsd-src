# <stdbit.h>: bit and byte utilities (C23 7.18)

.PATH: ${.PARSEDIR}

SRCS+=	stdc_bit_ceil.c \
	stdc_bit_floor.c \
	stdc_bit_width.c \
	stdc_count_ones.c \
	stdc_count_zeros.c \
	stdc_first_leading_one.c \
	stdc_first_leading_zero.c \
	stdc_first_trailing_one.c \
	stdc_first_trailing_zero.c \
	stdc_has_single_bit.c \
	stdc_leading_ones.c \
	stdc_leading_zeros.c \
	stdc_trailing_ones.c \
	stdc_trailing_zeros.c

MAN+=	stdbit.3 \
	stdc_bit_ceil.3 \
	stdc_bit_floor.3 \
	stdc_bit_width.3 \
	stdc_count_ones.3 \
	stdc_count_zeros.3 \
	stdc_first_leading_one.3 \
	stdc_first_leading_zero.3 \
	stdc_first_trailing_one.3 \
	stdc_first_trailing_zero.3 \
	stdc_has_single_bit.3 \
	stdc_leading_ones.3 \
	stdc_leading_zeros.3 \
	stdc_trailing_ones.3 \
	stdc_trailing_zeros.3

MLINKS+=	stdc_bit_ceil.3 stdc_bit_ceil_uc.3 stdc_bit_ceil.3 stdc_bit_ceil_us.3 stdc_bit_ceil.3 stdc_bit_ceil_ui.3
MLINKS+=	stdc_bit_ceil.3 stdc_bit_ceil_ul.3 stdc_bit_ceil.3 stdc_bit_ceil_ull.3
MLINKS+=	stdc_bit_floor.3 stdc_bit_floor_uc.3 stdc_bit_floor.3 stdc_bit_floor_us.3 stdc_bit_floor.3 stdc_bit_floor_ui.3
MLINKS+=	stdc_bit_floor.3 stdc_bit_floor_ul.3 stdc_bit_floor.3 stdc_bit_floor_ull.3
MLINKS+=	stdc_bit_width.3 stdc_bit_width_uc.3 stdc_bit_width.3 stdc_bit_width_us.3 stdc_bit_width.3 stdc_bit_width_ui.3
MLINKS+=	stdc_bit_width.3 stdc_bit_width_ul.3 stdc_bit_width.3 stdc_bit_width_ull.3
MLINKS+=	stdc_count_ones.3 stdc_count_ones_uc.3 stdc_count_ones.3 stdc_count_ones_us.3 stdc_count_ones.3 stdc_count_ones_ui.3
MLINKS+=	stdc_count_ones.3 stdc_count_ones_ul.3 stdc_count_ones.3 stdc_count_ones_ull.3
MLINKS+=	stdc_count_zeros.3 stdc_count_zeros_uc.3 stdc_count_zeros.3 stdc_count_zeros_us.3 stdc_count_zeros.3 stdc_count_zeros_ui.3
MLINKS+=	stdc_count_zeros.3 stdc_count_zeros_ul.3 stdc_count_zeros.3 stdc_count_zeros_ull.3
MLINKS+=	stdc_first_leading_one.3 stdc_first_leading_one_uc.3 stdc_first_leading_one.3 stdc_first_leading_one_us.3 stdc_first_leading_one.3 stdc_first_leading_one_ui.3
MLINKS+=	stdc_first_leading_one.3 stdc_first_leading_one_ul.3 stdc_first_leading_one.3 stdc_first_leading_one_ull.3
MLINKS+=	stdc_first_leading_zero.3 stdc_first_leading_zero_uc.3 stdc_first_leading_zero.3 stdc_first_leading_zero_us.3 stdc_first_leading_zero.3 stdc_first_leading_zero_ui.3
MLINKS+=	stdc_first_leading_zero.3 stdc_first_leading_zero_ul.3 stdc_first_leading_zero.3 stdc_first_leading_zero_ull.3
MLINKS+=	stdc_first_trailing_one.3 stdc_first_trailing_one_uc.3 stdc_first_trailing_one.3 stdc_first_trailing_one_us.3 stdc_first_trailing_one.3 stdc_first_trailing_one_ui.3
MLINKS+=	stdc_first_trailing_one.3 stdc_first_trailing_one_ul.3 stdc_first_trailing_one.3 stdc_first_trailing_one_ull.3
MLINKS+=	stdc_first_trailing_zero.3 stdc_first_trailing_zero_uc.3 stdc_first_trailing_zero.3 stdc_first_trailing_zero_us.3 stdc_first_trailing_zero.3 stdc_first_trailing_zero_ui.3
MLINKS+=	stdc_first_trailing_zero.3 stdc_first_trailing_zero_ul.3 stdc_first_trailing_zero.3 stdc_first_trailing_zero_ull.3
MLINKS+=	stdc_has_single_bit.3 stdc_has_single_bit_uc.3 stdc_has_single_bit.3 stdc_has_single_bit_us.3 stdc_has_single_bit.3 stdc_has_single_bit_ui.3
MLINKS+=	stdc_has_single_bit.3 stdc_has_single_bit_ul.3 stdc_has_single_bit.3 stdc_has_single_bit_ull.3
MLINKS+=	stdc_leading_ones.3 stdc_leading_ones_uc.3 stdc_leading_ones.3 stdc_leading_ones_us.3 stdc_leading_ones.3 stdc_leading_ones_ui.3
MLINKS+=	stdc_leading_ones.3 stdc_leading_ones_ul.3 stdc_leading_ones.3 stdc_leading_ones_ull.3
MLINKS+=	stdc_leading_zeros.3 stdc_leading_zeros_uc.3 stdc_leading_zeros.3 stdc_leading_zeros_us.3 stdc_leading_zeros.3 stdc_leading_zeros_ui.3
MLINKS+=	stdc_leading_zeros.3 stdc_leading_zeros_ul.3 stdc_leading_zeros.3 stdc_leading_zeros_ull.3
MLINKS+=	stdc_trailing_ones.3 stdc_trailing_ones_uc.3 stdc_trailing_ones.3 stdc_trailing_ones_us.3 stdc_trailing_ones.3 stdc_trailing_ones_ui.3
MLINKS+=	stdc_trailing_ones.3 stdc_trailing_ones_ul.3 stdc_trailing_ones.3 stdc_trailing_ones_ull.3
MLINKS+=	stdc_trailing_zeros.3 stdc_trailing_zeros_uc.3 stdc_trailing_zeros.3 stdc_trailing_zeros_us.3 stdc_trailing_zeros.3 stdc_trailing_zeros_ui.3
MLINKS+=	stdc_trailing_zeros.3 stdc_trailing_zeros_ul.3 stdc_trailing_zeros.3 stdc_trailing_zeros_ull.3
