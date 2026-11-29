/*
 * utkenc.inc - EA MicroTalk encoder, from utkencode by Andrew D'Addesio ("Fatbag"), public domain
 * (UNLICENSE, see UNLICENSE in this folder; https://github.com/daddesio/utkencode, commit e0b13fa).
 *
 * Generated from utkencode.c by keeping its encoding code as it is and leaving out the command line,
 * the wav reading and the file writing (getopt, main, print_*, read_data, write_data, flush_data,
 * file_exists, read_dec_places). Renamed so it can sit beside utk.h's decoder in one program:
 * utk_rc_table -> ue_rc_table, rc_to_lpc -> ue_rc_to_lpc, interpolate -> ue_interpolate, and the
 * macros MIN, MAX, CLAMP, ROUND, ABS, READ*, WRITE* -> UE_*. The frame loop of its main() is in
 * ue_encode() at the end, writing to memory instead of a file. Not thread-safe (static state, as the
 * original). Our own code: ue_encode(), and one fix in encode_huffman(): zero_counts[] is cleared
 * first. With halved innovation and a = 1 the original reads zero_counts[107] before setting it (its
 * zero-run search starts at 105 to match the decoder), so its output depended on stack contents
 * (different with -O0 and -O2; found with valgrind). Cleared, position 107 is coded as a value.
 */
#include <stdint.h>
#include <string.h>

#define UE_MIN(x,y) ((x)<(y)?(x):(y))
#define UE_MAX(x,y) ((x)>(y)?(x):(y))
#define UE_CLAMP(x,min,max) ((x)<(min)?(min):(x)>(max)?(max):(x))
#define UE_ROUND(x) ((int)((x)>=0?((x)+0.5):((x)-0.5)))
#define UE_ABS(x) ((x)>=0?(x):-(x))

#define UE_READ16(x) ((x)[0]|((x)[1]<<8))
#define UE_READ32(x) ((x)[0]|((x)[1]<<8)|((x)[2]<<16)|((x)[3]<<24))

#define UE_WRITE16(d,s) (d)[0]=(uint8_t)(s),(d)[1]=(uint8_t)((s)>>8)
#define UE_WRITE32(d,s) (d)[0]=(uint8_t)(s),(d)[1]=(uint8_t)((s)>>8),\
	(d)[2]=(uint8_t)((s)>>16),(d)[3]=(uint8_t)((s)>>24)

static const float ue_rc_table[64] = {
	0,
	-.99677598476409912109375, -.99032700061798095703125, -.983879029750823974609375, -.977430999279022216796875,
	-.970982015132904052734375, -.964533984661102294921875, -.958085000514984130859375, -.9516370296478271484375,
	-.930754005908966064453125, -.904959976673126220703125, -.879167020320892333984375, -.853372991085052490234375,
	-.827579021453857421875, -.801786005496978759765625, -.775991976261138916015625, -.75019800662994384765625,
	-.724404990673065185546875, -.6986110210418701171875, -.6706349849700927734375, -.61904799938201904296875,
	-.567460000514984130859375, -.515873014926910400390625, -.4642859995365142822265625, -.4126980006694793701171875,
	-.361110985279083251953125, -.309523999691009521484375, -.257937014102935791015625, -.20634900033473968505859375,
	-.1547619998455047607421875, -.10317499935626983642578125, -.05158700048923492431640625,
	0,
	+.05158700048923492431640625, +.10317499935626983642578125, +.1547619998455047607421875, +.20634900033473968505859375,
	+.257937014102935791015625, +.309523999691009521484375, +.361110985279083251953125, +.4126980006694793701171875,
	+.4642859995365142822265625, +.515873014926910400390625, +.567460000514984130859375, +.61904799938201904296875,
	+.6706349849700927734375, +.6986110210418701171875, +.724404990673065185546875, +.75019800662994384765625,
	+.775991976261138916015625, +.801786005496978759765625, +.827579021453857421875, +.853372991085052490234375,
	+.879167020320892333984375, +.904959976673126220703125, +.930754005908966064453125, +.9516370296478271484375,
	+.958085000514984130859375, +.964533984661102294921875, +.970982015132904052734375, +.977430999279022216796875,
	+.983879029750823974609375, +.99032700061798095703125, +.99677598476409912109375
};


static int bitrate = 32000;
static int halved_innovation = 1;
static int huffman_threshold = 24;
static int inngain_sig = 64;
static float inngain_base = 1.068f;

static float input_samples[12+432];
static float adaptive_codebook[324+432];
static uint8_t compressed_buffer[1024];
static uint8_t inn_buffers[2][256];
static float prev_rc[12];
static float innovation[5+108+5];
static float inn_gains[64];

struct bit_writer_context {
	uint8_t written_bits_count;
	size_t pos;
	uint8_t *buffer;
};

static void bwc_init(struct bit_writer_context *bwc, uint8_t *buffer)
{
	bwc->written_bits_count = 0;
	bwc->pos = 0;
	bwc->buffer = buffer;
	bwc->buffer[0] = 0;
}

static void bwc_write_bits(struct bit_writer_context *bwc, unsigned value,
	uint8_t count)
{
	unsigned x = value << bwc->written_bits_count;

	bwc->buffer[bwc->pos] |= (uint8_t)x;
	bwc->written_bits_count += count;

	while (bwc->written_bits_count >= 8) {
		x >>= 8;
		bwc->buffer[++bwc->pos] = (uint8_t)x;
		bwc->written_bits_count -= 8;
	}
}

static void bwc_pad(struct bit_writer_context *bwc)
{
	if (bwc->written_bits_count != 0) {
		bwc->buffer[++bwc->pos] = 0;
		bwc->written_bits_count = 0;
	}
}

static unsigned quantize(float value, const float *alphabet, size_t alphabet_size)
{
	unsigned i;
	unsigned min_idx = 0;
	float min_distance = UE_ABS(value - alphabet[0]);

	for (i = 1; i < alphabet_size; i++) {
		float distance = UE_ABS(value - alphabet[i]);

		if (distance < min_distance) {
			min_distance = distance;
			min_idx = i;
		}
	}

	return min_idx;
}


static void find_autocorrelations(float *r, const float *samples)
{
	int i, j;

	for (i = 0; i < 13; i++) {
		r[i] = 0;
		for (j = 0; j < 432 - i; j++)
			r[i] += samples[j]*samples[j+i];
	}
}

static void levinson_durbin_symmetric(float *x, float *k,
    const float *r, const float *y)
{
	float a[12]; /* the forward vector */
	float e; /* prediction error */
	int i;

	if (r[0] <= 1.0f/32768.0f && r[0] >= -1.0f/32768.0f)
		goto zero;

	a[0] = 1;
	e = r[0];
	x[0] = y[0]/r[0];

	for (i = 1; i < 12; i++) {
		float u, m;
		float a_temp[12];
		int j;

		u = 0.0f;
		for (j = 0; j < i; j++)
			u += a[j]*r[i-j];

		k[i-1] = -u/e; /* reflection coefficient i-1 */
		e += u*k[i-1]; /* update e to the new value e - u*u/e */

		if (e <= 1.0f/32768.0f && e >= -1.0f/32768.0f)
			goto zero;

		memcpy(a_temp, a, i*sizeof(float));
		a[i] = 0.0f;
		for (j = 1; j <= i; j++)
			a[j] += k[i-1]*a_temp[i-j];

		m = y[i];
		for (j = 0; j < i; j++)
			m -= x[j]*r[i-j];
		m /= e;

		x[i] = 0.0f;
		for (j = 0; j <= i; j++)
			x[j] += m*a[i-j];
	}

	k[11] = -x[11];

	return;

zero:
	for (i = 0; i < 12; i++)
		x[i] = 0.0f;
	for (i = 0; i < 12; i++)
		k[i] = 0.0f;
}

static void ue_rc_to_lpc(float *x, const float *k)
{
	float a[13]; /* the forward vector */
	unsigned i, j;
	a[0] = 1;

	for (i = 1; i < 13; i++) {
		float a_temp[12];
		memcpy(a_temp, a, i*sizeof(float));
		a[i] = 0.0f;
		for (j = 1; j <= i; j++)
			a[j] += k[i-1]*a_temp[i-j];
	}

	for (i = 1; i < 13; i++)
		x[i-1] = -a[i];
}

static void find_rc(float *rc, const float *samples)
{
	float r[13];
	float lpc[12];
	find_autocorrelations(r, samples);
	levinson_durbin_symmetric(lpc, rc, r, r+1);
}

static void find_excitation(float *excitation, const float *source,
	int length, const float *lpc)
{
	int i, j;

	for (i = 0; i < length; i++) {
		float prediction = 0.0f;
		for (j = 0; j < 12; j++)
			prediction += lpc[j]*source[i-1-j];
		excitation[i] = source[i] - prediction;
	}
}

static void find_pitch(int *pitch_lag, float *pitch_gain,
	const float *excitation)
{
	int max_corr_offset = 108;
	float max_corr_value = 0.0f;
	float history_energy;
	float gain;
	int i, j;

	/* Find the optimal pitch lag. */
	for (i = 108; i < 324; i++) {
		float corr = 0.0f;
		for (j = 0; j < 108; j++)
			corr += excitation[j]*excitation[j-i];
		if (corr > max_corr_value) {
			max_corr_offset = i;
			max_corr_value = corr;
		}
	}

	/* Find the optimal pitch gain. */
	history_energy = 0.0f;
	for (i = 0; i < 108; i++) {
		float value = excitation[i-max_corr_offset];
		history_energy += value*value;
	}

	if (history_energy >= 1/32768.0f) {
		gain = max_corr_value / history_energy;
		gain = UE_CLAMP(gain, 0.0f, 1.0f);

		*pitch_lag = max_corr_offset;
		*pitch_gain = gain;
	} else {
		*pitch_lag = 108;
		*pitch_gain = 0.0f;
	}
}

static void ue_interpolate(float *x, int a, int z)
{
	int i;

	if (z) {
		for (i = !a; i < 108; i+=2)
			x[i] = 0.0f;
	} else {
		for (i = !a; i < 108; i+=2)
			x[i]
				= (x[i-1]+x[i+1]) * .5973859429f
				- (x[i-3]+x[i+3]) * .1145915613f
				+ (x[i-5]+x[i+5]) * .0180326793f;
	}
}

static float interpolation_error(int a, int z, const float *x)
{
	float error = 0.0f;
	int i;

	if (z) {
		for (i = !a; i < 108; i+=2)
			error += x[i]*x[i];
	} else {
		for (i = !a; i < 108; i+=2) {
			float prediction
				= (x[i-1]+x[i+1]) * .5973859429f
				- (x[i-3]+x[i+3]) * .1145915613f
				+ (x[i-5]+x[i+5]) * .0180326793f;
			error += (prediction - x[i])*(prediction - x[i]);
		}
	}

	return error;
}

static void find_a_z_flags(int *a, int *z, const float *innovation)
{
	/* Find the a and z flags such that the least error is introduced
	** in the downsampling step. In case of a tie (e.g. in silence),
	** prefer using the zero flag. Thus, we will test in the order:
	** (a=0,z=1), (a=1,z=1), (a=0,z=0), (a=1,z=1). */
	float error;
	float best_error;
	int best_a = 0, best_z = 1;

	best_error = interpolation_error(0, 1, innovation);

	error = interpolation_error(1, 1, innovation);
	if (error < best_error) {
		best_error = error;
		best_a = 1, best_z = 1;
	}

	error = interpolation_error(0, 0, innovation);
	if (error < best_error) {
		best_error = error;
		best_a = 0, best_z = 0;
	}

	error = interpolation_error(1, 0, innovation);
	if (error < best_error) {
		best_error = error;
		best_a = 1, best_z = 0;
	}

	*a = best_a;
	*z = best_z;
}

struct huffman_code {
	uint16_t bits_value;
	uint16_t bits_count;
};

static const struct huffman_code huffman_models[2][13+1+13] = {
	/* model 0 */
	{
		/* -13 */ {16255, 16},
		/* -12 */ {8063, 15},
		/* -11 */ {3967, 14},
		/* -10 */ {1919, 13},
		/*  -9 */ {895, 12},
		/*  -8 */ {383, 11},
		/*  -7 */ {127, 10},
		/*  -6 */ {63, 8},
		/*  -5 */ {31, 7},
		/*  -4 */ {15, 6},
		/*  -3 */ {7, 5},
		/*  -2 */ {3, 4},
		/*  -1 */ {2, 2},
		/*   0 */ {0, 2},
		/*  +1 */ {1, 2},
		/*  +2 */ {11, 4},
		/*  +3 */ {23, 5},
		/*  +4 */ {47, 6},
		/*  +5 */ {95, 7},
		/*  +6 */ {191, 8},
		/*  +7 */ {639, 10},
		/*  +8 */ {1407, 11},
		/*  +9 */ {2943, 12},
		/* +10 */ {6015, 13},
		/* +11 */ {12159, 14},
		/* +12 */ {24447, 15},
		/* +13 */ {49023, 16}
	},

	/* model 1 */
	{
		/* -13 */ {8127, 15},
		/* -12 */ {4031, 14},
		/* -11 */ {1983, 13},
		/* -10 */ {959, 12},
		/*  -9 */ {447, 11},
		/*  -8 */ {191, 10},
		/*  -7 */ {63, 9},
		/*  -6 */ {31, 7},
		/*  -5 */ {15, 6},
		/*  -4 */ {7, 5},
		/*  -3 */ {3, 4},
		/*  -2 */ {1, 3},
		/*  -1 */ {2, 3},
		/*   0 */ {0, 2},
		/*  +1 */ {6, 3},
		/*  +2 */ {5, 3},
		/*  +3 */ {11, 4},
		/*  +4 */ {23, 5},
		/*  +5 */ {47, 6},
		/*  +6 */ {95, 7},
		/*  +7 */ {319, 9},
		/*  +8 */ {703, 10},
		/*  +9 */ {1471, 11},
		/* +10 */ {3007, 12},
		/* +11 */ {6079, 13},
		/* +12 */ {12223, 14},
		/* +13 */ {24511, 15}
	}
};

static void encode_huffman(struct bit_writer_context *bwc,
	float *innovation_out, int *bits_used_out, float *error_out,
	const float *innovation_in, int halved_innovation,
	int pow, int a, int z)
{
	int interval = halved_innovation ? 2 : 1;
	float inn_gain;
	float total_error = 0.0f;
	int counter;
	int values[108];
	int zero_counts[108];
	int model;
	int bits_start, bits_end;
	int i;

	memset(zero_counts, 0, sizeof zero_counts);	/* ours: see the note at the top */
	inn_gain = inn_gains[pow];
	if (!z)
		inn_gain *= 0.5f;

	bits_start = 8*bwc->pos + bwc->written_bits_count;

	if (halved_innovation)
		bwc_write_bits(bwc, pow | (a<<6) | (z<<7), 8);
	else
		bwc_write_bits(bwc, pow, 6);

	for (i = a; i < 108; i += interval) {
		float e;

		values[i] = UE_ROUND(UE_CLAMP(
			innovation_in[i]/inn_gain, -13.0f, 13.0f));

		innovation_out[i] = inn_gain*values[i];

		e = innovation_out[i] - innovation_in[i];
		total_error += e*e;
	}

	*error_out = total_error;

	/* Find the zero runs at each position i (how many zeros
	** in a row there are at position i).
	** When interval=2 and a=1, start the search from i=105 instead
	** of 107 in order to duplicate the off-by-one mistake in the
	** decoder. (Thus, we will subtract a instead of adding.)
	** For details, see: http://wiki.niotso.org/UTK */
	counter = 0;
	for (i = 108 - interval - a; i >= 0; i -= interval) {
		if (values[i] == 0)
			counter++;
		else
			counter = 0;
		zero_counts[i] = counter;
	}

	i = a;
	model = 0;
	while (i < 108) {
		if (zero_counts[i] >= 7) {
			int length = UE_MIN(zero_counts[i], 70);

			if (model == 0)
				bwc_write_bits(bwc, 255 | ((length-7)<<8), 14);
			else
				bwc_write_bits(bwc, 127 | ((length-7)<<7), 13);

			model = 0;
			i += length * interval;
		} else {
			int value = values[i];

			bwc_write_bits(bwc,
				huffman_models[model][13+value].bits_value,
				huffman_models[model][13+value].bits_count);

			model = (value < -1 || value > 1);
			i += interval;
		}
	}

	bits_end = 8*bwc->pos + bwc->written_bits_count;
	*bits_used_out = bits_end - bits_start;
}

static void encode_triangular(struct bit_writer_context *bwc,
	float *innovation_out, int *bits_used_out, float *error_out,
	const float *innovation_in, int halved_innovation,
	int pow, int a, int z)
{
	int interval = halved_innovation ? 2 : 1;
	float inn_gain;
	float total_error = 0.0f;
	int bits_start, bits_end;
	int i;

	inn_gain = 2.0f*inn_gains[pow];
	if (!z)
		inn_gain *= 0.5f;

	bits_start = 8*bwc->pos + bwc->written_bits_count;

	if (halved_innovation)
		bwc_write_bits(bwc, pow | (a<<6) | (z<<7), 8);
	else
		bwc_write_bits(bwc, pow, 6);

	for (i = a; i < 108; i += interval) {
		float e;
		int value = UE_ROUND(UE_CLAMP(
			innovation_in[i]/inn_gain, -1.0f, 1.0f));

		if (value > 0)
			bwc_write_bits(bwc, 3, 2);
		else if (value < 0)
			bwc_write_bits(bwc, 1, 2);
		else
			bwc_write_bits(bwc, 0, 1);

		innovation_out[i] = inn_gain*value;

		e = innovation_out[i] - innovation_in[i];
		total_error += e*e;
	}

	bits_end = 8*bwc->pos + bwc->written_bits_count;
	*bits_used_out = bits_end - bits_start;

	*error_out = total_error;
}

static void low_pass_innovation(float *x, int a, int z)
{
	/* Apply a weak low-pass filter to the innovation signal suitable for
	** downsampling it by 1/2. Note that, since we are throwing out all
	** x[m] samples where m != a+2*k for integer k, we only have to filter
	** the x[n] samples where n = a+2*k. */
	int i;

	/* filter coeffs: (GNU Octave)
	** n = 10; b = sinc((-n/4):.5:(n/4)).*hamming(n+9)(5:(n+5))' */
	for (i = a; i < 108; i+=2)
		x[i] = (z ? 1.0f : 0.5f)*(x[i]
			+ (x[i-1]+x[i+1]) * 0.6189590521549956f
			+ (x[i-3]+x[i+3]) * -0.1633990749076792f
			+ (x[i-5]+x[i+5]) * 0.05858453198856907f);
}

struct innovation_encoding {
	struct bit_writer_context bwc;
	float innovation[108];
	int bits_used;
	float error;
};

static void encode_innovation(struct bit_writer_context *bwc,
	float *innovation, int halved_innovation, int use_huffman,
	int *bits_used, int target_bit_count)
{
	int a = 0, z = 1;
	struct innovation_encoding encodings[2];
	int m = 0;

	if (halved_innovation) {
		find_a_z_flags(&a, &z, innovation);
		low_pass_innovation(innovation, a, z);
	}

	if (use_huffman) {
		/* Encode using the Huffman model. */
		int interval = halved_innovation ? 2 : 1;
		float max_value = 0.0f;
		int min_pow;
		int best_distance = 0;
		int pow;
		int i;

		/* Find the minimum innovation power such that the innovation
		** signal doesn't clip anywhere in time. (We consider clipping
		** a sample by <=0.5 of a quantization level to be okay since
		** the sample already rounds down [towards zero].) */
		for (i = a; i < 108; i += interval) {
			float value = UE_ABS(innovation[i]);
			if (value > max_value)
				max_value = value;
		}
		for (i = 62; i >= 0; i--) {
			if (inn_gains[i]*(!z ? 0.5f : 1.0f)*13.5f
				< max_value)
				break;
		}
		min_pow = i+1;

		/* Find the innovation gain that results in the closest
		** to the target bitrate without clipping occurring. */
		for (pow = min_pow; pow <= 63; pow++) {
			int distance;

			bwc_init(&encodings[m].bwc, inn_buffers[m]);
			bwc_write_bits(&encodings[m].bwc, bwc->buffer[bwc->pos],
				bwc->written_bits_count);

			encode_huffman(&encodings[m].bwc,
				encodings[m].innovation,
				&encodings[m].bits_used,
				&encodings[m].error,
				innovation, halved_innovation,
				pow, a, z);

			distance = UE_ABS(encodings[m].bits_used
				- target_bit_count);
			if (pow == min_pow || distance < best_distance) {
				best_distance = distance;
				m = !m; /* swap the buffers */
			}
		}
	} else {
		/* Encode using the triangular noise model. */
		float best_error = 0.0f;
		int pow;

		/* Find the innovation gain that results in
		** the highest quality. */
		for (pow = 0; pow <= 63; pow++) {
			bwc_init(&encodings[m].bwc, inn_buffers[m]);
			bwc_write_bits(&encodings[m].bwc, bwc->buffer[bwc->pos],
				bwc->written_bits_count);

			encode_triangular(&encodings[m].bwc,
				encodings[m].innovation,
				&encodings[m].bits_used,
				&encodings[m].error,
				innovation, halved_innovation,
				pow, a, z);

			if (pow == 0 || encodings[m].error < best_error) {
				best_error = encodings[m].error;
				m = !m; /* swap the buffers */
			}
		}
	}

	/* Swap the buffers again to return back to our best encoding. */
	m = !m;

	/* Write this encoding out to the UTK bitstream. */
	memcpy(&bwc->buffer[bwc->pos], encodings[m].bwc.buffer,
		encodings[m].bwc.pos+1);
	bwc->pos += encodings[m].bwc.pos;
	bwc->written_bits_count = encodings[m].bwc.written_bits_count;

	/* Update the innovation signal with the quantized version. */
	memcpy(innovation, encodings[m].innovation, 108*sizeof(float));
	if (halved_innovation)
		ue_interpolate(innovation, a, z);

	*bits_used = encodings[m].bits_used;
}


/*
 * Encodes n 16-bit samples (22,050 Hz) as a raw MicroTalk 10:1 stream at the given bit rate (the
 * stream utkencode writes after its 32-byte UTM0 header), into a new malloc'd buffer. Returns its
 * length, or 0 on failure. Same settings as utkencode's defaults (halved innovation, Huffman
 * threshold 24, innovation gain 64 x 1.068^n).
 */
static size_t ue_encode(const int16_t *pcm, size_t n, int bits_per_second, unsigned char **out)
{
	struct bit_writer_context bwc;
	size_t cap = n + 1024, len = 0, pos = 0;
	unsigned char *o = (unsigned char *)malloc(cap);
	int i, j;
	*out = NULL;
	if (!o) return 0;
	bitrate = bits_per_second;
	halved_innovation = 1; huffman_threshold = 24; inngain_sig = 64; inngain_base = 1.068f;
	memset(compressed_buffer, 0, sizeof compressed_buffer);
	bwc_init(&bwc, compressed_buffer);
#define UE_FLUSH() do { if (len + bwc.pos > cap) { unsigned char *g; cap = (len + bwc.pos) * 2; g = (unsigned char *)realloc(o, cap); \
		if (!g) { free(o); return 0; } o = g; } memcpy(o + len, bwc.buffer, bwc.pos); len += bwc.pos; \
		bwc.buffer[0] = bwc.buffer[bwc.pos]; bwc.pos = 0; } while (0)
	bwc_write_bits(&bwc, halved_innovation, 1);
	bwc_write_bits(&bwc, 32 - huffman_threshold, 4);
	bwc_write_bits(&bwc, inngain_sig/8 - 1, 4);
	bwc_write_bits(&bwc, UE_ROUND((inngain_base - 1.04f)*1000.0f), 6);
	UE_FLUSH();
	for (i = 0; i < 12; i++) input_samples[i] = 0.0f;
	for (i = 0; i < 324; i++) adaptive_codebook[i] = 0.0f;
	for (i = 0; i < 12; i++) prev_rc[i] = 0.0f;
	for (i = 0; i < 5; i++) innovation[i] = 0.0f;
	for (i = 5+108; i < 5+108+5; i++) innovation[i] = 0.0f;
	inn_gains[0] = inngain_sig;
	for (i = 1; i < 64; i++) inn_gains[i] = inn_gains[i-1]*inngain_base;
	while (pos < n) {
		int samples_to_read = (int)UE_MIN(n - pos, 432);
		float rc[12], rc_delta[12];
		int use_huffman = 0;
		for (i = 0; i < samples_to_read; i++) input_samples[12+i] = (float)pcm[pos + i];
		for (i = samples_to_read; i < 432; i++) input_samples[12+i] = 0.0f;
		pos += samples_to_read;
		find_rc(rc, input_samples+12);
		for (i = 0; i < 4; i++) {
			int idx = 1+quantize(rc[i], ue_rc_table+1, 63);
			bwc_write_bits(&bwc, idx, 6);
			rc[i] = ue_rc_table[idx];
			if (i == 0 && idx < huffman_threshold) use_huffman = 1;
		}
		for (i = 4; i < 12; i++) {
			int idx = quantize(rc[i], ue_rc_table+16, 32);
			bwc_write_bits(&bwc, idx, 5);
			rc[i] = ue_rc_table[16+idx];
		}
		for (i = 0; i < 12; i++) rc_delta[i] = (rc[i] - prev_rc[i])/4.0f;
		memcpy(rc, prev_rc, 12*sizeof(float));
		for (i = 0; i < 4; i++) {
			float lpc[12];
			for (j = 0; j < 12; j++) rc[j] += rc_delta[j];
			ue_rc_to_lpc(lpc, rc);
			find_excitation(adaptive_codebook+324+12*i, input_samples+12+12*i, i < 3 ? 12 : 396, lpc);
		}
		memcpy(input_samples, &input_samples[432], 12*sizeof(float));
		memcpy(prev_rc, rc, 12*sizeof(float));
		for (i = 0; i < 4; i++) {
			float *excitation = adaptive_codebook+324+108*i;
			int pitch_lag, idx, bits_used;
			float pitch_gain;
			find_pitch(&pitch_lag, &pitch_gain, excitation);
			bwc_write_bits(&bwc, pitch_lag - 108, 8);
			idx = UE_ROUND(pitch_gain*15.0f);
			bwc_write_bits(&bwc, idx, 4);
			pitch_gain = (float)idx/15.0f;
			for (j = 0; j < 108; j++) innovation[5+j] = excitation[j] - pitch_gain*excitation[j-pitch_lag];
			encode_innovation(&bwc, &innovation[5], halved_innovation, use_huffman, &bits_used,
				UE_ROUND(bitrate * 432 / 22050 / 4) - 18);
			for (j = 0; j < 108; j++) excitation[j] = innovation[5+j] + pitch_gain*excitation[j-pitch_lag];
		}
		memcpy(adaptive_codebook, &adaptive_codebook[432], 324*sizeof(float));
		UE_FLUSH();
	}
	bwc_pad(&bwc);
	UE_FLUSH();
#undef UE_FLUSH
	*out = o;
	return len;
}
