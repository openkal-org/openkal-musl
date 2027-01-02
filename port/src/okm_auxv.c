/* `getauxval', in place of musl's src/misc/getauxval.c: the vector this port's start
 * states (okm_start.c), and on 64-bit ARM the two words by which a program chooses
 * among several ways to do a thing.
 *
 * WHICH INSTRUCTIONS THE PROGRAM MAY USE. Linux passes AT_HWCAP and AT_HWCAP2 to a
 * program it starts, and no other system does: an image asked, was told that there is
 * no such entry, and took the way every processor of the architecture has. Libraries
 * that choose by these words need nothing made for an image. openkal answers the
 * architecture's identification registers (0.27.13, clause 7.33); the words are made of
 * them by the kernel's own table (arch/arm64/kernel/cpufeature.c), each bit with the
 * field and the least value that state it.
 *
 * FOUR ARE NEVER STATED. HWCAP_CPUID would have a program read the registers itself,
 * which another system than Linux ends it for; HWCAP_EVTSTRM is a thing of that
 * kernel's. Of the signing of pointers and of the matrix instructions (SME) a program
 * that is told goes on to ask its kernel by a call this library has not. */
#include "okm.h"
#include "okm_opt.h"

#include <errno.h>
#include <sys/auxv.h>
#include "libc.h"

#if defined(__aarch64__) && OKM_HAS_TASK
#ifndef KAL_TASK_PROP_INSTRUCTIONS      /* openkal 0.27.13 */
int kal_task_instructions(kal_uintptr word, kal_u64* out);
#endif
extern __typeof(kal_task_instructions) kal_task_instructions __attribute__((__weak__));

enum { PFR0 = 0x20, PFR1 = 0x21, ZFR0 = 0x24, ISAR0 = 0x30, ISAR1 = 0x31, ISAR2 = 0x32, MMFR2 = 0x3a };
struct stated { unsigned char word, at, least, bit; };

static const struct stated first[] = {
	{ PFR0, 16, 1, 9 },   { PFR0, 20, 1, 10 },  { PFR0, 32, 1, 22 },  { PFR0, 48, 1, 24 },   /* FPHP, ASIMDHP, SVE, DIT */
	{ PFR1, 4, 2, 28 },                                                                      /* SSBS */
	{ ISAR0, 4, 1, 3 },   { ISAR0, 4, 2, 4 },   { ISAR0, 8, 1, 5 },                          /* AES, PMULL, SHA1 */
	{ ISAR0, 12, 1, 6 },  { ISAR0, 12, 2, 21 }, { ISAR0, 16, 1, 7 },  { ISAR0, 20, 2, 8 },   /* SHA2, SHA512, CRC32, ATOMICS */
	{ ISAR0, 28, 1, 12 }, { ISAR0, 32, 1, 17 }, { ISAR0, 36, 1, 18 }, { ISAR0, 40, 1, 19 },  /* ASIMDRDM, SHA3, SM3, SM4 */
	{ ISAR0, 44, 1, 20 }, { ISAR0, 48, 1, 23 }, { ISAR0, 52, 1, 27 },                        /* ASIMDDP, ASIMDFHM, FLAGM */
	{ ISAR1, 0, 1, 16 },  { ISAR1, 12, 1, 13 }, { ISAR1, 16, 1, 14 },                        /* DCPOP, JSCVT, FCMA */
	{ ISAR1, 20, 1, 15 }, { ISAR1, 20, 2, 26 }, { ISAR1, 36, 1, 29 },                        /* LRCPC, ILRCPC, SB */
	{ MMFR2, 32, 1, 25 },                                                                    /* USCAT */
};
static const struct stated second[] = {
	{ ISAR0, 52, 2, 7 },  { ISAR0, 60, 1, 16 },                                              /* FLAGM2, RNG */
	{ ISAR1, 0, 2, 0 },   { ISAR1, 32, 1, 8 },  { ISAR1, 44, 1, 14 }, { ISAR1, 44, 2, 32 },  /* DCPODP, FRINT, BF16, EBF16 */
	{ ISAR1, 48, 1, 15 }, { ISAR1, 52, 1, 13 },                                              /* DGH, I8MM */
	{ ISAR2, 0, 2, 31 },  { ISAR2, 4, 1, 21 },  { ISAR2, 16, 1, 43 }, { ISAR2, 20, 1, 44 },  /* WFXT, RPRES, MOPS, HBC */
	{ ISAR2, 48, 1, 35 }, { ISAR2, 52, 1, 34 },                                              /* RPRFM, CSSC */
	{ ZFR0, 0, 1, 1 },    { ZFR0, 4, 1, 2 },    { ZFR0, 4, 2, 3 },    { ZFR0, 16, 1, 4 },    /* SVE2, SVEAES, SVEPMULL, SVEBITPERM */
	{ ZFR0, 20, 1, 12 },  { ZFR0, 20, 2, 33 },  { ZFR0, 32, 1, 5 },   { ZFR0, 40, 1, 6 },    /* SVEBF16, SVE_EBF16, SVESHA3, SVESM4 */
	{ ZFR0, 44, 1, 9 },   { ZFR0, 52, 1, 10 },  { ZFR0, 56, 1, 11 },                         /* SVEI8MM, SVEF32MM, SVEF64MM */
};

static unsigned long stated_by(const struct stated* of, size_t n)
{
	unsigned long answer = 0;
	kal_u64 value = 0;
	for (size_t i = 0, held = 0; i < n; i++) {
		if (of[i].word != held) {
			held = of[i].word;
			if (kal_task_instructions(0xc000u | of[i].word, &value) != kal_ok) value = 0;
		}
		if ((value >> of[i].at & 15) >= of[i].least) answer |= 1ul << of[i].bit;
	}
	return answer;
}

/* Of the two words; zero where the environment cannot say. What does not change while
 * the program runs is asked for once: bit 63 of a word that is kept says that it is, and
 * neither of the two has it. */
static unsigned long instructions(unsigned long item)
{
	static volatile unsigned long kept[2];
	const int which = item == AT_HWCAP2;
	unsigned long answer = kept[which];
	if (!answer) {
		kal_u64 has = 0;
		if (kal_task_instructions && kal_task_instructions(0xc000u | PFR0, &has) == kal_ok) {
			answer = which ? stated_by(second, sizeof second / sizeof *second) : stated_by(first, sizeof first / sizeof *first);
			if (!which) answer |= (has >> 16 & 15) != 15 ? 1ul : 0, answer |= (has >> 20 & 15) != 15 ? 2ul : 0;   /* FP, ASIMD */
			/* The fields of both are signed, and 15 states that there is none of it. */
			if (!which && (has >> 16 & 15) == 15) answer &= ~(1ul << 9);
			if (!which && (has >> 20 & 15) == 15) answer &= ~(1ul << 10);
		}
		kept[which] = answer |= 1ul << 63;
	}
	return answer & ~(1ul << 63);
}
#endif

unsigned long __getauxval(unsigned long item)
{
	size_t* auxv = libc.auxv;
	if (item == AT_SECURE) return libc.secure;
#if defined(__aarch64__) && OKM_HAS_TASK
	if (item == AT_HWCAP || item == AT_HWCAP2) return instructions(item);
#endif
	for (; *auxv; auxv += 2)
		if (*auxv == item) return auxv[1];
	errno = ENOENT;
	return 0;
}
weak_alias(__getauxval, getauxval);
