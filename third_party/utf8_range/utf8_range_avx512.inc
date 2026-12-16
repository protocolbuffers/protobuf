#include <immintrin.h>

/* AVX-512BW port of utf8_range_sse.inc: same range-table algorithm, 64 bytes
 * per iteration. See utf8_range_sse.inc for the derivation of the tables.
 *
 * Differences from the SSE version:
 *  - Byte shifts across the 64-byte vector use alignr_epi64 + alignr_epi8
 *    (AVX512F + AVX512BW only, no VBMI needed).
 *  - The final partial block (< 64 bytes) is handled with a zero-masked load
 *    instead of the scalar tail. Zero padding is ASCII; a truncated multibyte
 *    sequence at the end of the input is caught because its expected
 *    continuation bytes land on the zero padding and fail the range check.
 *  - Errors are accumulated in a 64-bit mask instead of a vector.
 */

/* Returns concat(prev, cur) shifted right so that result[i] = cur[i - K] for
 * i >= K and prev[64 + i - K] otherwise (K in 1..3). */
#define UTF8_RANGE_PREV512(cur, prev, K)                                   \
  _mm512_alignr_epi8((cur), _mm512_alignr_epi64((cur), (prev), 6), 16 - (K))

static FORCE_INLINE_ATTR __mmask64 utf8_range_Avx512BlockError(
    __m512i input, __m512i prev_input, __m512i* first_len_out,
    __m512i prev_first_len) {
  const __m512i first_len_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3));
  const __m512i first_range_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 8, 8, 8));
  const __m512i range_min_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0x00, 0x80, 0x80, 0x80, 0xA0, 0x80, 0x90, 0x80, 0xC2, 0x7F,
                    0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F));
  const __m512i range_max_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0x7F, 0xBF, 0xBF, 0xBF, 0xBF, 0x9F, 0xBF, 0x8F, 0xF4, 0x80,
                    0x80, 0x80, 0x80, 0x80, 0x80, 0x80));
  const __m512i df_ee_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0));
  const __m512i ef_fe_table = _mm512_broadcast_i32x4(
      _mm_setr_epi8(0, 3, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0));

  const __m512i high_nibbles =
      _mm512_and_si512(_mm512_srli_epi16(input, 4), _mm512_set1_epi8(0x0F));
  const __m512i first_len = _mm512_shuffle_epi8(first_len_table, high_nibbles);
  __m512i range = _mm512_shuffle_epi8(first_range_table, high_nibbles);

  /* Second byte: range |= first_len << 1 byte */
  range = _mm512_or_si512(range,
                          UTF8_RANGE_PREV512(first_len, prev_first_len, 1));
  /* Third byte: range |= sat_sub(first_len, 1) << 2 bytes */
  __m512i tmp1 = _mm512_subs_epu8(first_len, _mm512_set1_epi8(1));
  __m512i tmp2 = _mm512_subs_epu8(prev_first_len, _mm512_set1_epi8(1));
  range = _mm512_or_si512(range, UTF8_RANGE_PREV512(tmp1, tmp2, 2));
  /* Fourth byte: range |= sat_sub(first_len, 2) << 3 bytes */
  tmp1 = _mm512_subs_epu8(first_len, _mm512_set1_epi8(2));
  tmp2 = _mm512_subs_epu8(prev_first_len, _mm512_set1_epi8(2));
  range = _mm512_or_si512(range, UTF8_RANGE_PREV512(tmp1, tmp2, 3));

  /* Adjust second byte range for special first bytes (E0, ED, F0, F4) */
  const __m512i shift1 = UTF8_RANGE_PREV512(input, prev_input, 1);
  const __m512i pos = _mm512_sub_epi8(shift1, _mm512_set1_epi8((char)0xEF));
  tmp1 = _mm512_subs_epu8(pos, _mm512_set1_epi8(-16));
  __m512i range2 = _mm512_shuffle_epi8(df_ee_table, tmp1);
  tmp2 = _mm512_adds_epu8(pos, _mm512_set1_epi8(112));
  range2 = _mm512_add_epi8(range2, _mm512_shuffle_epi8(ef_fe_table, tmp2));
  range = _mm512_add_epi8(range, range2);

  const __m512i min_range = _mm512_shuffle_epi8(range_min_table, range);
  const __m512i max_range = _mm512_shuffle_epi8(range_max_table, range);

  *first_len_out = first_len;
  return _mm512_cmplt_epi8_mask(input, min_range) |
         _mm512_cmpgt_epi8_mask(input, max_range);
}

/* Whole input of 1..16 bytes: the same algorithm on one zero-masked 16-byte
 * load. With nothing before the block every shift is an in-lane pslldq, which
 * avoids the latency of the 512-bit cross-lane shifts for short strings.
 * Returns nonzero if the input is not valid UTF-8 (including a sequence
 * truncated by the end of the input). */
static FORCE_INLINE_ATTR int utf8_range_Avx512SmallError(const char* data,
                                                          size_t len) {
  const __m128i first_len_table =
      _mm_setr_epi8(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3);
  const __m128i first_range_table =
      _mm_setr_epi8(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 8, 8, 8);
  const __m128i range_min_table =
      _mm_setr_epi8(0x00, 0x80, 0x80, 0x80, 0xA0, 0x80, 0x90, 0x80, 0xC2, 0x7F,
                    0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F);
  const __m128i range_max_table =
      _mm_setr_epi8(0x7F, 0xBF, 0xBF, 0xBF, 0xBF, 0x9F, 0xBF, 0x8F, 0xF4, 0x80,
                    0x80, 0x80, 0x80, 0x80, 0x80, 0x80);
  const __m128i df_ee_table =
      _mm_setr_epi8(0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0);
  const __m128i ef_fe_table =
      _mm_setr_epi8(0, 3, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
  /* Lead byte in the last three positions needing more bytes than remain;
   * only matters when len == 16 (otherwise those bytes are zero padding and
   * truncation shows up as a range error on the padding). */
  const __m128i max_tail = _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1,
                                         -1, -1, -1, -1, (char)(0xF0 - 1),
                                         (char)(0xE0 - 1), (char)(0xC0 - 1));

  const __m128i input =
      _mm_maskz_loadu_epi8((__mmask16)(0xFFFFu >> (16 - len)), data);
  if (_mm_movemask_epi8(input) == 0) return 0; /* all ASCII */
  const __m128i high_nibbles =
      _mm_and_si128(_mm_srli_epi16(input, 4), _mm_set1_epi8(0x0F));
  const __m128i first_len = _mm_shuffle_epi8(first_len_table, high_nibbles);
  __m128i range = _mm_shuffle_epi8(first_range_table, high_nibbles);
  range = _mm_or_si128(range, _mm_slli_si128(first_len, 1));
  range = _mm_or_si128(
      range, _mm_slli_si128(_mm_subs_epu8(first_len, _mm_set1_epi8(1)), 2));
  range = _mm_or_si128(
      range, _mm_slli_si128(_mm_subs_epu8(first_len, _mm_set1_epi8(2)), 3));
  const __m128i pos =
      _mm_sub_epi8(_mm_slli_si128(input, 1), _mm_set1_epi8((char)0xEF));
  __m128i range2 = _mm_shuffle_epi8(
      df_ee_table, _mm_subs_epu8(pos, _mm_set1_epi8(-16)));
  range2 = _mm_add_epi8(range2,
                        _mm_shuffle_epi8(ef_fe_table,
                                         _mm_adds_epu8(pos, _mm_set1_epi8(112))));
  range = _mm_add_epi8(range, range2);
  __m128i error =
      _mm_cmplt_epi8(input, _mm_shuffle_epi8(range_min_table, range));
  error = _mm_or_si128(
      error, _mm_cmpgt_epi8(input, _mm_shuffle_epi8(range_max_table, range)));
  error = _mm_or_si128(error, _mm_subs_epu8(input, max_tail));
  return !_mm_testz_si128(error, error);
}

static FORCE_INLINE_ATTR size_t utf8_range_ValidateUTF8Simd(
    const char* data_original, const char* data, const char* end,
    int return_position) {
  /* Handles the whole input (the caller does no scalar ASCII skipping);
   * data == data_original and end - data >= 1. */
  const __m512i max_tail = _mm512_set_epi8(
      (char)(0xC0 - 1), (char)(0xE0 - 1), (char)(0xF0 - 1), -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
      -1, -1, -1);
  if (end - data <= 16) {
    if (!utf8_range_Avx512SmallError(data, (size_t)(end - data))) {
      return return_position ? (size_t)(end - data) : 1;
    }
    return return_position ? utf8_range_ValidateUTF8Naive(data, end, 1) : 0;
  }

  __m512i prev_input = _mm512_setzero_si512();
  __m512i prev_first_len = _mm512_setzero_si512();
  __mmask64 error = 0;

  /* Skip whole 64-byte ASCII blocks. A zero |prev_input| stays correct after
   * this: an ASCII block leaves no pending continuation bytes. */
  while (end - data > 64 &&
         _mm512_movepi8_mask(_mm512_loadu_si512((const void*)data)) == 0) {
    data += 64;
  }

  /* Stop with 1..64 bytes left so the last block always goes through the
   * masked path below, which also catches a sequence truncated by |end|. */
  while (end - data > 64) {
    const __m512i input = _mm512_loadu_si512((const void*)data);
    __m512i first_len;
    const __mmask64 block_error = utf8_range_Avx512BlockError(
        input, prev_input, &first_len, prev_first_len);
    if (return_position) {
      if (block_error) break;
    } else {
      error |= block_error;
    }
    prev_input = input;
    prev_first_len = first_len;
    data += 64;
  }

  if (end - data <= 64) {
    /* Final block (1..64 bytes). Masked-off bytes are never read, so the
     * masked load cannot fault past |end|. A full block uses a plain load:
     * on Zen 4 an all-ones-mask load measured ~7 ns slower per call. */
    const size_t rem = (size_t)(end - data);
    const __m512i input =
        rem == 64 ? _mm512_loadu_si512((const void*)data)
                  : _mm512_maskz_loadu_epi8(~0ULL >> (64 - rem), data);
    /* Lead byte in the last three positions of the previous block that
     * still needs continuation bytes (F0+ at 61, E0+ at 62, C0+ at 63). */
    const __m512i prev_over = _mm512_subs_epu8(prev_input, max_tail);
    if (_mm512_movepi8_mask(input) == 0 &&
        _mm512_test_epi8_mask(prev_over, prev_over) == 0) {
      /* All-ASCII final block and nothing pending from the previous one. */
      if (!return_position) return error == 0;
      return (size_t)(end - data_original);
    }
    /* Bytes past |end| are zero (ASCII); when rem < 64 an error reported
     * there means a multibyte sequence was truncated by |end|. When
     * rem == 64 there is no padding, so check the last three positions of
     * this block the same way. For rem < 64 those positions are zero. */
    const __m512i over = _mm512_subs_epu8(input, max_tail);
    __m512i first_len;
    const __mmask64 block_error =
        utf8_range_Avx512BlockError(input, prev_input, &first_len,
                                    prev_first_len) |
        _mm512_test_epi8_mask(over, over);
    if (!return_position) {
      return (error | block_error) == 0;
    }
    if (block_error == 0) {
      return (size_t)(end - data_original);
    }
  }

  /* return_position and an error lies in the block starting at |data|.
   * Step back to the start of the last codepoint of the previous block (an
   * ASCII byte if that block was skipped as ASCII) and finish with the
   * scalar validator. */
  if (data == data_original) {
    return utf8_range_ValidateUTF8Naive(data, end, return_position);
  }
  data -= utf8_range_CodepointSkipBackwards(
      _mm_extract_epi32(_mm512_extracti32x4_epi32(prev_input, 3), 3));
  return (data - data_original) +
         utf8_range_ValidateUTF8Naive(data, end, return_position);
}

#undef UTF8_RANGE_PREV512
