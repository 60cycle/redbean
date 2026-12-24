// Predecoded instructions (podxt; not part of MAME's interpreter).
//
// The firmware runs the same few hundred instructions every audio frame, so each program memory word keeps a handler
// that already knows the instruction's form: which memory access, which direction, which compute operation. That
// takes the opcode decoding, and the hard-to-predict branches that come with it, out of the run loop. The handlers
// are the sharcop_* handlers of sharcops.hxx with those choices made at compile time; any form without one decodes
// to the sharcop_* handler itself, so results are the same either way.

// Compute operations with an inline form (see compute_fast). CK_OTHER is anything else: COMPUTE's switch.
enum : int { CK_NONE, CK_FMUL_FADD, CK_FMUL_FSUB, CK_FMUL, CK_FADD, CK_FSUB, CK_OTHER, CK_COUNT };

static constexpr int compute_kind(uint32_t compute)
{
	if (!compute)
		return CK_NONE;
	if ((compute & 0x7e0000) == 0x580000)
		return (compute & 0x10000) ? CK_FMUL_FSUB : CK_FMUL_FADD;
	switch (compute & 0x7ff000)
	{
		case 0x081000: return CK_FADD;
		case 0x082000: return CK_FSUB;
		case 0x130000: return CK_FMUL;
		default: return CK_OTHER;
	}
}

// The compute operations without an inline form that the firmware uses, each with the bits of the compute field that
// select it (the others are its registers). An instruction with one of them gets, when it is decoded, a function that
// does only that operation: COMPUTE with its switches already decided. Anything not listed still goes through
// COMPUTE, so the list only decides what is fast.
#define COMPUTE_OPS(X) \
	X(0x001000, 0x7ff000) /* Rn = Rx + Ry */ \
	X(0x002000, 0x7ff000) /* Rn = Rx - Ry */ \
	X(0x00a000, 0x7ff000) /* COMP(Rx, Ry) */ \
	X(0x021000, 0x7ff000) /* Rn = PASS Rx */ \
	X(0x022000, 0x7ff000) /* Rn = -Rx */ \
	X(0x029000, 0x7ff000) /* Rn = Rx + 1 */ \
	X(0x02a000, 0x7ff000) /* Rn = Rx - 1 */ \
	X(0x030000, 0x7ff000) /* Rn = ABS Rx */ \
	X(0x040000, 0x7ff000) /* Rn = Rx AND Ry */ \
	X(0x041000, 0x7ff000) /* Rn = Rx OR Ry */ \
	X(0x042000, 0x7ff000) /* Rn = Rx XOR Ry */ \
	X(0x043000, 0x7ff000) /* Rn = NOT Rx */ \
	X(0x061000, 0x7ff000) /* Rn = MIN(Rx, Ry) */ \
	X(0x062000, 0x7ff000) /* Rn = MAX(Rx, Ry) */ \
	X(0x089000, 0x7ff000) /* Fn = (Fx + Fy) / 2 */ \
	X(0x08a000, 0x7ff000) /* COMP(Fx, Fy) */ \
	X(0x0a1000, 0x7ff000) /* Fn = PASS Fx */ \
	X(0x0a2000, 0x7ff000) /* Fn = -Fx */ \
	X(0x0b0000, 0x7ff000) /* Fn = ABS Fx */ \
	X(0x0c4000, 0x7ff000) /* Fn = RECIPS Fx */ \
	X(0x0c5000, 0x7ff000) /* Fn = RSQRTS Fx */ \
	X(0x0c9000, 0x7ff000) /* Rn = FIX Fx */ \
	X(0x0ca000, 0x7ff000) /* Fn = FLOAT Rx */ \
	X(0x0d9000, 0x7ff000) /* Rn = FIX Fx BY Ry */ \
	X(0x0da000, 0x7ff000) /* Fn = FLOAT Rx BY Ry */ \
	X(0x0e0000, 0x7ff000) /* Fn = Fx COPYSIGN Fy */ \
	X(0x0e1000, 0x7ff000) /* Fn = MIN(Fx, Fy) */ \
	X(0x0e2000, 0x7ff000) /* Fn = MAX(Fx, Fy) */ \
	X(0x0e3000, 0x7ff000) /* Fn = CLIP Fx BY Fy */ \
	X(0x0f0000, 0x7ff000) /* Fa = Fx + Fy, Fs = Fx - Fy: one for each Fs, which is in the operation's bits */ \
	X(0x0f1000, 0x7ff000) X(0x0f2000, 0x7ff000) X(0x0f3000, 0x7ff000) X(0x0f4000, 0x7ff000) X(0x0f5000, 0x7ff000) \
	X(0x0f6000, 0x7ff000) X(0x0f7000, 0x7ff000) X(0x0f8000, 0x7ff000) X(0x0f9000, 0x7ff000) X(0x0fa000, 0x7ff000) \
	X(0x0fb000, 0x7ff000) X(0x0fc000, 0x7ff000) X(0x0fd000, 0x7ff000) X(0x0fe000, 0x7ff000) X(0x0ff000, 0x7ff000) \
	X(0x144000, 0x7ff000) /* the multiplier's forms: MRF = Rx * Ry and the like, see compute_mul_generic */ \
	X(0x14c000, 0x7ff000) \
	X(0x170000, 0x7ff000) \
	X(0x178000, 0x7ff000) \
	X(0x179000, 0x7ff000) \
	X(0x17c000, 0x7ff000) \
	X(0x17e000, 0x7ff000) \
	X(0x19a000, 0x7ff000) \
	X(0x1b8000, 0x7ff000) \
	X(0x1ba000, 0x7ff000) \
	X(0x1bc000, 0x7ff000) \
	X(0x1f8000, 0x7ff000) \
	X(0x200000, 0x7fc000) /* Rn = LSHIFT Rx BY Ry */ \
	X(0x220000, 0x7fc000) /* Rn = Rn OR LSHIFT Rx BY Ry */ \
	X(0x2cc000, 0x7fc000) /* BTST Rx BY Ry */ \
	X(0x400000, 0x7f0000) /* Rn = MRxF and the like */ \
	X(0x410000, 0x7f0000) /* MRxF = Rn and the like */ \
	X(0x440000, 0x7f0000) /* Rm = Rxm * Rym (SSFR), Ra = Rxa + Rya */ \
	X(0x450000, 0x7f0000) /* Rm = Rxm * Rym (SSFR), Ra = Rxa - Rya */ \
	X(0x5c0000, 0x7f0000) /* Fm = Fxm * Fym, Fa = (Fxa + Fya) / 2 */ \
	X(0x5d0000, 0x7f0000) /* Fm = Fxm * Fym, Fa = ABS Fxa */ \
	X(0x5f0000, 0x7f0000) /* Fm = Fxm * Fym, Fa = MIN(Fxa, Fya) */

// Whether a memory access or a register move of the same instruction may be done before the operation instead of
// after it (lop_immmod_other): the operation must be one that cannot fail, as then the order would show in what is
// left behind. Of the list above those are the ALU's and the pairs of a multiplication with an ALU operation; the
// multiplier's own forms and the moves from and to its result registers have cases that stop the emulation.
static constexpr bool compute_movable(uint32_t compute)
{
	if (compute & 0x400000)
	{
		const unsigned multiop = (compute >> 16) & 0x3f;
		return multiop == 0x04 || multiop == 0x05 || multiop == 0x1c || multiop == 0x1d || multiop == 0x1f;
	}
	return ((compute >> 20) & 0x3) == 0;
}

// The data registers such an operation reads or changes, a bit each, by the fields of the word that COMPUTE's switch
// hands to it: a field that the operation does not use is not a register (it is zero, which would be R0).
static constexpr unsigned compute_regs(uint32_t compute)
{
	const unsigned n = 1u << ((compute >> 8) & 0xf), x = 1u << ((compute >> 4) & 0xf), y = 1u << (compute & 0xf);
	if (compute & 0x400000)	// two results, and two operands each from a quarter of the registers
		return 1u << ((compute >> 16) & 0xf) | 1u << ((compute >> 12) & 0xf) | n | 1u << ((compute >> 6) & 0x3) |
			1u << (((compute >> 4) & 0x3) + 4) | 1u << (((compute >> 2) & 0x3) + 8) | 1u << ((compute & 0x3) + 12);
	const unsigned op = (compute >> 12) & 0xff;
	if ((op & 0x70) == 0x70)	// sum and difference at once: the second result's register is in the operation's bits
		return 1u << (op & 0xf) | n | x | y;
	switch (op)
	{
		case 0x0a: case 0x8a:	// COMP: two operands, no result
			return x | y;
		case 0x21: case 0x22: case 0x29: case 0x2a: case 0x30: case 0x43:	// one operand
		case 0xa1: case 0xa2: case 0xb0: case 0xc4: case 0xc5: case 0xc9: case 0xca:
			return n | x;
		default:
			return n | x | y;
	}
}

// compute is Sel in the bits of Mask: with those known here, the compiler keeps the one case of COMPUTE's switches
template <uint32_t Sel, uint32_t Mask>
void adsp21062_device::compute_op(adsp21062_device *d, uint32_t compute)
{
	d->compute_any(Sel | (compute & ~Mask));
}

void adsp21062_device::compute_op_any(adsp21062_device *d, uint32_t compute)
{
	d->COMPUTE(compute);
}

adsp21062_device::compute_fn adsp21062_device::compute_fn_of(uint32_t compute)
{
#define X(sel, mask) if ((compute & mask) == sel) return &adsp21062_device::compute_op<sel, mask>;
	COMPUTE_OPS(X)
#undef X
	return &adsp21062_device::compute_op_any;
}

template <int K>
ATTR_FORCE_INLINE void adsp21062_device::compute_k(uint32_t opcode, const pm_args &args)
{
	if (K == CK_FMUL_FADD || K == CK_FMUL_FSUB)
	{
		int const fm = (opcode >> 12) & 0xf;
		int const fa = (opcode >> 8) & 0xf;
		int const fxm = (opcode >> 6) & 0x3;
		int const fym = ((opcode >> 4) & 0x3) + 4;
		int const fxa = ((opcode >> 2) & 0x3) + 8;
		int const fya = (opcode & 0x3) + 12;
		if (K == CK_FMUL_FSUB)
			compute_fmul_fsub(fm, fxm, fym, fa, fxa, fya);
		else
			compute_fmul_fadd(fm, fxm, fym, fa, fxa, fya);
	}
	else if (K == CK_FADD)
		compute_fadd((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_FSUB)
		compute_fsub((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_FMUL)
		compute_fmul((opcode >> 8) & 0xf, (opcode >> 4) & 0xf, opcode & 0xf);
	else if (K == CK_OTHER)
		args.o.compute(this, opcode);
}

template <auto F>
void adsp21062_device::fop_call(adsp21062_device *d, pm_cell *cell)
{
	(d->*F)(cell->word, d->notes_of(cell));
}

// A direct jump on a condition to one of the WAIT_SPAN instructions before it, and nothing else: not a call, no loop
// abort, not delayed, no interrupt cleared. It may be the end of a wait: see wait_loop. (Without a condition it is
// the end of a loop that goes round for other reasons, as the firmware's main loop does once a frame.)
static constexpr uint32_t WAIT_SPAN = 3;
static constexpr bool wait_jump(uint64_t op, uint32_t pc)
{
	return ((op >> 39) & 0x1ff) == 0x0c && !(op & (1ULL << 38 | 1ULL << 26 | 1ULL << 24)) && op_get_cond(op) != 0x1f
		&& pc - uint32_t(op & 0xffffff) - 1 < WAIT_SPAN;
}

// What every program memory word starts as, and goes back to when it is written. (The cell comes as an argument
// because the core's pc is not always the instruction's address: at a loop end it is already the loop's top.)
void adsp21062_device::fop_decode(adsp21062_device *d, pm_cell *cell)
{
	bool simple = false;
	cell->fn = d->decode_fast(cell->word, simple, d->pm_arg[cell - d->pmem]);
	if (simple)
		cell->word |= PM_SIMPLE;
	else if (wait_jump(cell->word, 0x8000 + uint32_t(cell - d->pmem)))
		cell->fn = &adsp21062_device::fop_wait_jump;
	cell->fn(d, cell);
}

// Such a jump: the jump, and once it has been taken what wait_loop makes of the loop that it closes. (Not when
// tracing: the hook is there to see every instruction.)
void adsp21062_device::fop_wait_jump(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	c.opcode = cell->word & 0xffffffffffffULL;
	d->sharcop_direct_jump();
	if (c.daddr == uint32_t(c.opcode & 0xffffff) && !d->trace)
		d->wait_loop(0x8000 + uint32_t(cell - d->pmem));
}

/* compute (sharcop_compute) */
template <int K, bool T>
ATTR_FORCE_INLINE void adsp21062_device::fop_compute(uint64_t op, const pm_args &args)
{
	if (T || IF_CONDITION_CODE_slow(op_get_cond(op)))
		compute_k<K>(op_get_compute(op), args);
}

/* compute / dreg <-> DM / dreg <-> PM (sharcop_compute_dreg_dm_dreg_pm) */
template <int K, bool DMD, bool PMD>
ATTR_FORCE_INLINE void adsp21062_device::fop_dm_pm(uint64_t op, const pm_args &args)
{
	int const pm_dreg = (op >> 23) & 0xf;
	int const pmm = op_get_pmm(op);
	int const pmi = op_get_pmi(op);
	int const dm_dreg = (op >> 33) & 0xf;
	int const dmm = op_get_dmm(op);
	int const dmi = op_get_dmi(op);

	uint32_t const parallel_pm_dreg = REG(pm_dreg);
	uint32_t const parallel_dm_dreg = REG(dm_dreg);

	compute_k<K>(op_get_compute(op), args);

	if (PMD)        // dreg -> PM
		pm_write32(PM_REG_I(pmi), parallel_pm_dreg);
	else            // PM -> dreg
		REG(pm_dreg) = pm_read32(PM_REG_I(pmi));
	PM_REG_I(pmi) += PM_REG_M(pmm);
	UPDATE_CIRCULAR_BUFFER_PM(pmi);

	if (DMD)        // dreg -> DM
		dm_write32(DM_REG_I(dmi), parallel_dm_dreg);
	else            // DM -> dreg
		REG(dm_dreg) = dm_read32(DM_REG_I(dmi));
	DM_REG_I(dmi) += DM_REG_M(dmm);
	UPDATE_CIRCULAR_BUFFER_DM(dmi);
}

/* compute / ureg <-> DM|PM, pre- or post-modify, always executed (sharcop_compute_ureg_dmpm_premod / _postmod) */
template <int K, bool POST, bool G, bool D, bool DREG>
ATTR_FORCE_INLINE void adsp21062_device::fop_ureg_dmpm(uint64_t op, const pm_args &args)
{
	int const i = (op >> 41) & 0x7;
	int const m = (op >> 38) & 0x7;
	int const ureg = (op >> 23) & 0xff;

	uint32_t const parallel_ureg = DREG ? uint32_t(REG(ureg)) : GET_UREG(ureg);

	compute_k<K>(op_get_compute(op), args);

	if (G)      /* PM */
	{
		uint32_t const a = POST ? PM_REG_I(i) : PM_REG_I(i) + PM_REG_M(m);
		if (D)      /* ureg -> PM */
		{
			if (!DREG && ureg == 0xdb)       /* PX register access is always 48-bit */
				pm_write48(a, m_core->px);
			else
				pm_write32(a, parallel_ureg);
		}
		else        /* PM <- ureg */
		{
			if (DREG)
				REG(ureg) = pm_read32(a);
			else if (ureg == 0xdb)       /* PX register access is always 48-bit */
				m_core->px = pm_read48(a);
			else
				SET_UREG(ureg, pm_read32(a));
		}
		if (POST)
		{
			PM_REG_I(i) += PM_REG_M(m);
			UPDATE_CIRCULAR_BUFFER_PM(i);
		}
	}
	else        /* DM */
	{
		uint32_t const a = POST ? DM_REG_I(i) : DM_REG_I(i) + DM_REG_M(m);
		if (D)      /* ureg -> DM */
			dm_write32(a, parallel_ureg);
		else if (DREG)
			REG(ureg) = dm_read32(a);
		else        /* DM <- ureg */
			SET_UREG(ureg, dm_read32(a));
		if (POST)
		{
			DM_REG_I(i) += DM_REG_M(m);
			UPDATE_CIRCULAR_BUFFER_DM(i);
		}
	}
}

/* compute / dreg <-> DM|PM, immediate modify, always executed (sharcop_compute_*_immmod) */
template <int K, bool PM, bool WR, bool U>
ATTR_FORCE_INLINE void adsp21062_device::fop_immmod(uint64_t op, const pm_args &args)
{
	int const dreg = (op >> 23) & 0xf;
	int const i = (op >> 41) & 0x7;
	int const mod = op_get_reladdr(op);

	uint32_t const parallel_dreg = REG(dreg);

	compute_k<K>(op_get_compute(op), args);

	uint32_t &index = PM ? PM_REG_I(i) : DM_REG_I(i);
	uint32_t const a = U ? index : index + mod;
	if (WR)
	{
		if (PM)
			pm_write32(a, parallel_dreg);
		else
			dm_write32(a, parallel_dreg);
	}
	else
		REG(dreg) = PM ? pm_read32(a) : dm_read32(a);
	if (U)      /* post-modify with update */
	{
		index += mod;
		if (PM)
			UPDATE_CIRCULAR_BUFFER_PM(i)
		else
			UPDATE_CIRCULAR_BUFFER_DM(i)
	}
}

/* compute / ureg <-> ureg, always executed (sharcop_compute_ureg_to_ureg) */
template <int K, bool SD, bool DD>
ATTR_FORCE_INLINE void adsp21062_device::fop_ureg2ureg(uint64_t op, const pm_args &args)
{
	int const src_ureg = op_get_ureg_src(op);
	int const dst_ureg = op_get_ureg_dst(op);

	uint32_t const parallel_ureg = SD ? uint32_t(REG(src_ureg)) : GET_UREG(src_ureg);

	compute_k<K>(op_get_compute(op), args);

	if (DD)
		REG(dst_ureg) = int32_t(parallel_ureg);
	else
		SET_UREG(dst_ureg, parallel_ureg);
}


// ---------------------------------------------------------------------------------------------
// Leaf handlers: the instructions the amp models are made of (the float multiply/add compute forms, data registers,
// internal RAM), written so the usual case is one straight piece of code with no calls. They check first and change
// the core only once nothing can go wrong: a NaN, infinity or denormal, an address outside internal RAM or a watched
// one hands the untouched instruction to its sharcop_* handler, which is what defines the result.

// the instruction's sharcop_* handler, as a tail call
#define LOP_BAIL() return d->m_sharc_fast[(cell->word >> 39) & 0x1ff](d, cell)

// Normal words of internal RAM: block 0 (0x8000-0x9FFF) or block 1 (0xC000-0xDFFF)
static constexpr bool ram_addr(uint32_t a) { return ((a - 0x8000) & ~0x4000u) < 0x2000; }

ATTR_FORCE_INLINE uint32_t adsp21062_device::ram_read(uint32_t a) const
{
	const uint32_t o = a - 0x8000;
	if (o & 0x4000)
		return halves_read(&blk[1][size_t(o & 0x1fff) * 2]);
	return uint32_t(pmem[o].word >> 16);
}

ATTR_FORCE_INLINE void adsp21062_device::ram_write(uint32_t a, uint32_t v)
{
	const uint32_t o = a - 0x8000;
	if (o & 0x4000)
		halves_write(&blk[1][size_t(o & 0x1fff) * 2], v);
	else
	{
		pmem[o].word = (pmem[o].word & 0xffff) | (uint64_t(v) << 16);
		pmem[o].fn = &adsp21062_device::fop_decode;
	}
}

// Two kinds of address outside internal RAM that the firmware uses in every frame, and that a leaf handler therefore
// does itself: block 1 read as 16-bit words, and the window of external RAM (ext_ram: the delay memory). What is read
// and written is what dm_read32 and dm_write32 would, by their slow path.
ATTR_FORCE_INLINE bool adsp21062_device::outer_addr(uint32_t a, bool write) const
{
	return a - ext_ram_base < ext_ram_words || (!write && a - 0x18000 < 0x4000);
}

ATTR_FORCE_INLINE uint32_t adsp21062_device::outer_read(uint32_t a) const
{
	if (const uint32_t o = a - ext_ram_base; o < ext_ram_words)
		return ext_ram[o];
	const uint16_t v = blk[1][a - 0x18000];
	return sse ? uint32_t(int32_t(int16_t(v))) : v;
}

ATTR_FORCE_INLINE void adsp21062_device::outer_write(uint32_t a, uint32_t v)
{
	ext_ram[a - ext_ram_base] = v;
}

// I += modifier, wrapped into the circular buffer [B, B+L) when L is set (UPDATE_CIRCULAR_BUFFER_*). at: what I holds.
template <class DAG>
ATTR_FORCE_INLINE void adsp21062_device::post_modify(DAG &dag, unsigned i, uint32_t at, uint32_t mod)
{
	uint32_t v = at + mod;
	if (const uint32_t l = dag.l[i]; l != 0)
	{
		const uint32_t b = dag.b[i];
		if (v >= b + l)
			v -= l;
		else if (v < b)
			v += l;
	}
	dag.i[i] = v;
}

// A product that is a normal number or zero: only MN to report (see fmul_bits). False otherwise.
ATTR_FORCE_INLINE bool adsp21062_device::product_plain(uint32_t r, uint32_t &a)
{
	if (const uint32_t v = (r << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;	// infinity, NaN (also from a NaN or infinite operand) or denormal
	a |= (r >> 25) & MN;
	return true;
}

// Fx * Fy when the product is one
ATTR_FORCE_INLINE bool adsp21062_device::fmul_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a)
{
	r = std::bit_cast<uint32_t>(std::bit_cast<float>(x) * std::bit_cast<float>(y));
	return product_plain(r, a);
}

// a float's bits: a normal number or a zero
static constexpr bool float_plain(uint32_t x)
{
	const uint32_t v = (x << 1) - 0x01000000u;
	return v < 0xfe000000u || v == 0xff000000u;
}

// A sum or difference of two normal numbers or zeros that is one itself: AN, AZ and AF to report, nothing to flush
// (see faddsub_bits). False otherwise.
ATTR_FORCE_INLINE bool adsp21062_device::sum_plain(uint32_t r, uint32_t &a)
{
	if (const uint32_t v = (r << 1) - 0x01000000u; v >= 0xfe000000u) [[unlikely]]
	{
		if (v != 0xff000000u)
			return false;
		a |= AZ;
	}
	a |= ((r >> 29) & AN) | AF;
	return true;
}

// Fx + Fy or Fx - Fy when the operands and the result are normal numbers or zeros
template <bool Sub>
ATTR_FORCE_INLINE bool adsp21062_device::faddsub_plain(uint32_t x, uint32_t y, uint32_t &r, uint32_t &a)
{
	if (const uint32_t v = (x << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;
	if (const uint32_t v = (y << 1) - 0x01000000u; v >= 0xfe000000u && v != 0xff000000u) [[unlikely]]
		return false;
	const float fx = std::bit_cast<float>(x), fy = std::bit_cast<float>(y);
	r = std::bit_cast<uint32_t>(Sub ? fx - fy : fx + fy);
	return sum_plain(r, a);
}

// What a leaf handler gets from the decoder in place of the word (pm_args), one number a byte:
// [0] to [5]  the compute operation's registers: for a multiplication with an addition or subtraction the
//             multiplier's two, the adder's two, then where the product and the sum go; for the others x, y and,
//             in [4], the result
// [6] to [8]  a memory access: the data register, the index register and the modify register (or the modifier
//             itself, signed); for a move between data registers its source and destination
// [9] to [11] the same for the second memory access (the one to DM when there are two)
enum { LA_X = 0, LA_Y, LA_XA, LA_YA, LA_N, LA_NA, LA_REG, LA_I, LA_M, LA_REG2, LA_I2, LA_M2 };

// one of them, as a number
#define LA(a, n) unsigned(uint8_t((a)[n]))

void adsp21062_device::leaf_compute_args(pm_args &args, int k, uint32_t compute)
{
	const auto set = [&args](int n, unsigned v) { args.a[n] = leaf_arg(v); };
	if (k == CK_FMUL_FADD || k == CK_FMUL_FSUB)
	{
		set(LA_X, (compute >> 6) & 0x3);
		set(LA_Y, ((compute >> 4) & 0x3) + 4);
		set(LA_XA, ((compute >> 2) & 0x3) + 8);
		set(LA_YA, (compute & 0x3) + 12);
		set(LA_N, (compute >> 12) & 0xf);
		set(LA_NA, (compute >> 8) & 0xf);
	}
	else
	{
		set(LA_X, (compute >> 4) & 0xf);
		set(LA_Y, compute & 0xf);
		set(LA_N, (compute >> 8) & 0xf);
	}
}

// The compute operation of kind K (not CK_OTHER) in two steps, so that a handler can make its other checks in between
// and keep few values at hand meanwhile. compute_check works the results out (r, and r2 for the sum or difference of
// the forms with two results) with the flags they set (f), and is false if the operation is not plain: nothing in the
// core has changed then. compute_commit puts them into the core.
template <int K>
ATTR_FORCE_INLINE bool adsp21062_device::compute_check(const sharc_internal_state &c, const leaf_arg *a, uint32_t &f, uint32_t &r, uint32_t &r2)
{
	if (K == CK_FMUL_FADD || K == CK_FMUL_FSUB)
		return fmul_plain(uint32_t(c.r[LA(a, LA_X)].r), uint32_t(c.r[LA(a, LA_Y)].r), r, f) &&
			faddsub_plain<K == CK_FMUL_FSUB>(uint32_t(c.r[LA(a, LA_XA)].r), uint32_t(c.r[LA(a, LA_YA)].r), r2, f);
	if (K == CK_FADD || K == CK_FSUB)
		return faddsub_plain<K == CK_FSUB>(uint32_t(c.r[LA(a, LA_X)].r), uint32_t(c.r[LA(a, LA_Y)].r), r, f);
	if (K == CK_FMUL)
		return fmul_plain(uint32_t(c.r[LA(a, LA_X)].r), uint32_t(c.r[LA(a, LA_Y)].r), r, f);
	return true;
}

template <int K>
ATTR_FORCE_INLINE void adsp21062_device::compute_commit(sharc_internal_state &c, const leaf_arg *a, uint32_t f, uint32_t r, uint32_t r2)
{
	if (K == CK_FMUL_FADD || K == CK_FMUL_FSUB)
	{
		c.astat = (c.astat & ~(MN | MV | MU | MI | AZ | AN | AV | AC | AS | AI)) | f;
		c.r[LA(a, LA_N)].r = int32_t(r);
		c.r[LA(a, LA_NA)].r = int32_t(r2);
	}
	else if (K == CK_FADD || K == CK_FSUB)
	{
		c.astat = (c.astat & ~(AZ | AN | AV | AC | AS | AI)) | f;
		c.r[LA(a, LA_N)].r = int32_t(r);
	}
	else if (K == CK_FMUL)
	{
		c.astat = (c.astat & ~(MN | MV | MU | MI)) | f;
		c.r[LA(a, LA_N)].r = int32_t(r);
	}
}

// Both at once: false means the core is untouched
template <int K>
ATTR_FORCE_INLINE bool adsp21062_device::compute_plain(sharc_internal_state &c, const leaf_arg *a)
{
	uint32_t f = 0, r = 0, r2 = 0;
	if (!compute_check<K>(c, a, f, r, r2))
		return false;
	compute_commit<K>(c, a, f, r, r2);
	return true;
}

/* compute, always executed (sharcop_compute) */
template <int K>
void adsp21062_device::lop_compute(adsp21062_device *d, pm_cell *cell)
{
	if (!compute_plain<K>(*d->m_core, d->args_of(cell)))
		LOP_BAIL();
}

/* compute / dreg <-> DM / dreg <-> PM (sharcop_compute_dreg_dm_dreg_pm) */
template <int K, bool DMD, bool PMD>
void adsp21062_device::lop_dm_pm(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const leaf_arg *const la = d->args_of(cell);
	uint32_t f = 0, r = 0, r2 = 0;
	if (!compute_check<K>(c, la, f, r, r2)) [[unlikely]]
		LOP_BAIL();
	const unsigned pmi = LA(la, LA_I), dmi = LA(la, LA_I2);
	const uint32_t pa = c.dag2.i[pmi], da = c.dag1.i[dmi];
	if (!ram_addr(pa) || !ram_addr(da) || (PMD && pa < d->watch_hi && pa >= d->watch_lo) || (DMD && da < d->watch_hi && da >= d->watch_lo)) [[unlikely]]
		LOP_BAIL();
	uint32_t const parallel_pm_dreg = PMD ? uint32_t(c.r[LA(la, LA_REG)].r) : 0;
	uint32_t const parallel_dm_dreg = DMD ? uint32_t(c.r[LA(la, LA_REG2)].r) : 0;
	compute_commit<K>(c, la, f, r, r2);

	if (PMD)        // dreg -> PM
		d->ram_write(pa, parallel_pm_dreg);
	else            // PM -> dreg
		c.r[LA(la, LA_REG)].r = int32_t(d->ram_read(pa));
	post_modify(c.dag2, pmi, pa, c.dag2.m[LA(la, LA_M)]);

	if (DMD)        // dreg -> DM
		d->ram_write(da, parallel_dm_dreg);
	else            // DM -> dreg
		c.r[LA(la, LA_REG2)].r = int32_t(d->ram_read(da));
	post_modify(c.dag1, dmi, da, c.dag1.m[LA(la, LA_M2)]);
}

// A counter loop of two instructions that may be a filter's sum of products (the firmware's speaker filters): 'cell',
// the loop's last instruction, and the one before it both multiply, add and fetch two values from memory
// (Fm = Fx * Fy, Fa = Fx + Fy, dreg = DM(I, M), dreg = PM(I, M)). fir_passes looks closer.
bool adsp21062_device::fir_loop(const pm_cell *cell) const
{
	return cell[0].fn == &adsp21062_device::lop_dm_pm<CK_FMUL_FADD, false, false> &&
		cell[-1].fn == &adsp21062_device::lop_dm_pm<CK_FMUL_FADD, false, false>;
}

// An index register that stays in internal RAM whatever the number of post-modifies: it is inside a circular buffer
// of at most a block's length that lies in internal RAM, and the modifier is no more than the buffer's length either
// way. Then post_modify leaves it inside the buffer, by induction: at most one length is ever to be put right.
static constexpr bool confined(uint32_t at, uint32_t mod, uint32_t l, uint32_t b)
{
	return l - 1 < 0x2000 && at - b < l && ram_addr(b) && ram_addr(b + l - 1) && mod + l <= 2 * l;
}

// what post_modify stores then
static constexpr uint32_t wrapped(uint32_t at, uint32_t mod, uint32_t l, uint32_t b)
{
	uint32_t v = at + mod;
	if (v - b >= l) [[unlikely]]	// outside the buffer, below or above
		v = v < b ? v + l : v - l;
	return v;
}

// Passes of such a loop in one piece, when its two instructions are the same and are a filter's step: the product
// goes where the sum takes it from, the sum is added up in place, and the two values fetched are the next product's
// operands (F8 = F0 * F4, F12 = F8 + F12, R0 = DM(I3, M0), R4 = PM(I8, M8)). The four registers, the two index
// registers and ASTAT are then kept here and stored when the run is over, and an instruction is what
// lop_dm_pm<CK_FMUL_FADD, false, false> does for it, less what it need not do every time:
// - the sum's operands are the product and the sum of the instruction before, which were found to be normal numbers
//   or zeros there; before the first instruction they are checked here;
// - the product is that of the two values fetched, whichever of them is Fx: a product that is a number is the same in
//   both orders, and one that is not ends the run before the instruction;
// - the addresses are in internal RAM because the index registers are confined to it, which is required here.
// (A product is looked at as bits before it is added to anything: the two must stay two operations, each rounded.)
// A pass is the loop's last instruction, which 'cell' is, and then the one at the top. As many are executed as fit
// into 'room' with an instruction to spare and are not the counter's last, and none of a pass in which an
// instruction is not plain: their handlers are what executes that one then. Nothing here is what run_simple checks
// between instructions (memory is read only), so what is left to do for each is what the loop end does: count, and
// keep ASTAT as it was before (in the core's astat_old and the two after it, where the caller has put what it had).
// The number of instructions executed.
uint32_t adsp21062_device::fir_passes(pm_cell *cell, uint32_t top, uint32_t room)
{
	constexpr uint32_t anew = MN | MV | MU | MI | AZ | AN | AV | AC | AS | AI;	// the flags an instruction puts anew (compute_commit)
	sharc_internal_state &c = *m_core;
	const leaf_arg *const la = args_of(cell);
	const unsigned rp = LA(la, LA_N), rs = LA(la, LA_NA), rpm = LA(la, LA_REG), rdm = LA(la, LA_REG2);
	if (std::memcmp(la, args_of(cell - 1), LA_M2 + 1) != 0 || rp != LA(la, LA_XA) || rs != LA(la, LA_YA) ||
		!((rpm == LA(la, LA_X) && rdm == LA(la, LA_Y)) || (rpm == LA(la, LA_Y) && rdm == LA(la, LA_X))))
		return 0;
	const unsigned pmi = LA(la, LA_I), dmi = LA(la, LA_I2);
	const uint32_t pm_mod = c.dag2.m[LA(la, LA_M)], pm_l = c.dag2.l[pmi], pm_b = c.dag2.b[pmi];
	const uint32_t dm_mod = c.dag1.m[LA(la, LA_M2)], dm_l = c.dag1.l[dmi], dm_b = c.dag1.b[dmi];
	uint32_t pa = c.dag2.i[pmi], da = c.dag1.i[dmi];
	// the product and the sum as the numbers they are: the sum then goes from one instruction to the next as one
	float product = std::bit_cast<float>(uint32_t(c.r[rp].r)), sum = std::bit_cast<float>(uint32_t(c.r[rs].r));
	if (!confined(pa, pm_mod, pm_l, pm_b) || !confined(da, dm_mod, dm_l, dm_b) ||
		!float_plain(std::bit_cast<uint32_t>(product)) || !float_plain(std::bit_cast<uint32_t>(sum)))
		return 0;

	uint32_t passes = c.curlcntr - 1;	// all but the counter's last
	if (const uint32_t fit = room > 2 ? (room - 1) >> 1 : 0; passes > fit)
		passes = fit;
	uint32_t from_pm = uint32_t(c.r[rpm].r), from_dm = uint32_t(c.r[rdm].r);
	uint32_t astat = c.astat;
	uint32_t before1 = c.astat_old, before2 = c.astat_old_old, before3 = c.astat_old_old_old;
	uint32_t done = 0;	// the passes executed
	for (; done != passes; ++done)
	{
		const float r = std::bit_cast<float>(from_pm) * std::bit_cast<float>(from_dm), r2 = product + sum;
		uint32_t f = 0;
		if (!product_plain(std::bit_cast<uint32_t>(r), f) || !sum_plain(std::bit_cast<uint32_t>(r2), f)) [[unlikely]]
			break;
		const uint32_t astat1 = (astat & ~anew) | f;
		const uint32_t pm1 = ram_read(pa), dm1 = ram_read(da);
		const uint32_t pa1 = wrapped(pa, pm_mod, pm_l, pm_b), da1 = wrapped(da, dm_mod, dm_l, dm_b);

		const float q = std::bit_cast<float>(pm1) * std::bit_cast<float>(dm1), q2 = r + r2;
		uint32_t g = 0;
		if (!product_plain(std::bit_cast<uint32_t>(q), g) || !sum_plain(std::bit_cast<uint32_t>(q2), g)) [[unlikely]]
			break;
		before3 = before1;
		before2 = astat;
		before1 = astat1;
		astat = (astat1 & ~anew) | g;
		product = q;
		sum = q2;
		from_pm = ram_read(pa1);
		from_dm = ram_read(da1);
		pa = wrapped(pa1, pm_mod, pm_l, pm_b);
		da = wrapped(da1, dm_mod, dm_l, dm_b);
	}
	if (done != 0)
	{
		c.r[rp].r = int32_t(std::bit_cast<uint32_t>(product));
		c.r[rs].r = int32_t(std::bit_cast<uint32_t>(sum));
		c.r[rpm].r = int32_t(from_pm);
		c.r[rdm].r = int32_t(from_dm);
		c.dag2.i[pmi] = pa;
		c.dag1.i[dmi] = da;
		c.astat = astat;
		c.curlcntr -= done;
		c.pc = top;	// both have it as their pc: the loop's last instruction runs with the pc already at the top
		c.astat_old = before1;
		c.astat_old_old = before2;
		c.astat_old_old_old = before3;
	}
	return done * 2;
}

/* compute / dreg <-> DM|PM, pre- or post-modify, always executed (sharcop_compute_ureg_dmpm_premod / _postmod) */
// (Outer: the same for an address outside internal RAM that outer_addr knows. The handler for internal RAM hands over
// to it before it has changed anything.)
template <int K, bool POST, bool G, bool D, bool Outer>
void adsp21062_device::lop_dreg_dmpm(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const leaf_arg *const la = d->args_of(cell);
	uint32_t f = 0, r = 0, r2 = 0;
	if (!compute_check<K>(c, la, f, r, r2)) [[unlikely]]
		LOP_BAIL();
	const unsigned i = LA(la, LA_I);

	sharc_internal_state::SHARC_DAG &dag = G ? c.dag2 : c.dag1;
	const uint32_t mod = dag.m[LA(la, LA_M)];
	const uint32_t at = dag.i[i];
	const uint32_t a = POST ? at : at + mod;
	const bool watched = D && a < d->watch_hi && a >= d->watch_lo;
	if constexpr (Outer)
	{
		if (!d->outer_addr(a, D) || watched)
			LOP_BAIL();
	}
	else if (!ram_addr(a) || watched) [[unlikely]]
		return lop_dreg_dmpm<K, POST, G, D, true>(d, cell);
	uint32_t const parallel_dreg = D ? uint32_t(c.r[LA(la, LA_REG)].r) : 0;
	compute_commit<K>(c, la, f, r, r2);

	if (D)
		Outer ? d->outer_write(a, parallel_dreg) : d->ram_write(a, parallel_dreg);
	else
		c.r[LA(la, LA_REG)].r = int32_t(Outer ? d->outer_read(a) : d->ram_read(a));
	if (POST)
		post_modify(dag, i, at, mod);
}

/* compute / dreg <-> DM|PM, immediate modify, always executed (sharcop_compute_*_immmod) */
template <int K, bool PM, bool WR, bool U, bool Outer>
void adsp21062_device::lop_immmod(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const leaf_arg *const la = d->args_of(cell);
	uint32_t f = 0, r = 0, r2 = 0;
	if (!compute_check<K>(c, la, f, r, r2)) [[unlikely]]
		LOP_BAIL();
	const unsigned i = LA(la, LA_I);
	uint32_t const mod = uint32_t(int32_t(int8_t(LA(la, LA_M))));

	sharc_internal_state::SHARC_DAG &dag = PM ? c.dag2 : c.dag1;
	const uint32_t at = dag.i[i];
	const uint32_t a = U ? at : at + mod;
	const bool watched = WR && a < d->watch_hi && a >= d->watch_lo;
	if constexpr (Outer)
	{
		if (!d->outer_addr(a, WR) || watched)
			LOP_BAIL();
	}
	else if (!ram_addr(a) || watched) [[unlikely]]
		return lop_immmod<K, PM, WR, U, true>(d, cell);
	uint32_t const parallel_dreg = WR ? uint32_t(c.r[LA(la, LA_REG)].r) : 0;
	compute_commit<K>(c, la, f, r, r2);

	if (WR)
		Outer ? d->outer_write(a, parallel_dreg) : d->ram_write(a, parallel_dreg);
	else
		c.r[LA(la, LA_REG)].r = int32_t(Outer ? d->outer_read(a) : d->ram_read(a));
	if (U)      /* post-modify with update */
		post_modify(dag, i, at, mod);
}

/* compute / dreg -> dreg, always executed (sharcop_compute_ureg_to_ureg) */
template <int K>
void adsp21062_device::lop_dreg2dreg(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const leaf_arg *const la = d->args_of(cell);
	uint32_t const parallel_dreg = uint32_t(c.r[LA(la, LA_REG)].r);
	if (!compute_plain<K>(c, la)) [[unlikely]]
		LOP_BAIL();
	c.r[LA(la, LA_I)].r = int32_t(parallel_dreg);
}

// The same forms with a compute operation that has no inline form (CK_OTHER): the function the decoder found for it
// is called where the others put their results into the core. The bytes, after the function: the data register, the
// index register and the modifier.
enum { LB_REG = 0, LB_I, LB_M };

/* compute, always executed (sharcop_compute) */
void adsp21062_device::lop_compute_other(adsp21062_device *d, pm_cell *cell)
{
	return d->other_of(cell)->compute(d, op_get_compute(cell->word));
}

/* compute / dreg <-> DM|PM, immediate modify, always executed (sharcop_compute_*_immmod) */
// The memory access comes first here and the compute operation last, as a jump to its function, where the sharcop_*
// handler computes first. The decoder gives an instruction this handler only if that cannot be told apart (see
// compute_movable): the operation reads and changes data registers, the multiplier's result registers and flags,
// never memory or an index register, and it cannot fail; a register that is stored is read before either; a register
// that is loaded is not one the operation reads or changes.
template <bool PM, bool WR, bool U>
void adsp21062_device::lop_immmod_other(adsp21062_device *d, pm_cell *cell)
{
	sharc_internal_state &c = *d->m_core;
	const other_args *const o = d->other_of(cell);
	const leaf_arg *const lb = o->b;
	const unsigned i = LA(lb, LB_I);
	uint32_t const mod = uint32_t(int32_t(int8_t(LA(lb, LB_M))));
	sharc_internal_state::SHARC_DAG &dag = PM ? c.dag2 : c.dag1;
	const uint32_t at = dag.i[i];
	const uint32_t a = U ? at : at + mod;
	if (!ram_addr(a) || (WR && a < d->watch_hi && a >= d->watch_lo)) [[unlikely]]
		LOP_BAIL();
	const compute_fn compute = o->compute;
	const uint32_t opcode = op_get_compute(cell->word);	// taken before the access: an instruction can write over itself
	if (WR)
		d->ram_write(a, uint32_t(c.r[LA(lb, LB_REG)].r));
	else
		c.r[LA(lb, LB_REG)].r = int32_t(d->ram_read(a));
	if (U)      /* post-modify with update */
		post_modify(dag, i, at, mod);
	return compute(d, opcode);
}

#undef LOP_BAIL
#undef LA

#define FOP(...) &adsp21062_device::fop_call<&adsp21062_device::__VA_ARGS__>
#define LOP(...) &adsp21062_device::__VA_ARGS__
#define LOP_BB(f, ...) { { LOP(f<__VA_ARGS__, false, false>), LOP(f<__VA_ARGS__, false, true>) }, { LOP(f<__VA_ARGS__, true, false>), LOP(f<__VA_ARGS__, true, true>) } }
#define LOP_EACH_K(X) { X(CK_NONE), X(CK_FMUL_FADD), X(CK_FMUL_FSUB), X(CK_FMUL), X(CK_FADD), X(CK_FSUB) }
#define FOP_BB(f, ...) { { FOP(f<__VA_ARGS__, false, false>), FOP(f<__VA_ARGS__, false, true>) }, { FOP(f<__VA_ARGS__, true, false>), FOP(f<__VA_ARGS__, true, true>) } }
#define FOP_EACH_K(X) { X(CK_NONE), X(CK_FMUL_FADD), X(CK_FMUL_FSUB), X(CK_FMUL), X(CK_FADD), X(CK_FSUB), X(CK_OTHER) }

// A register an instruction can load without consequences beyond the register itself: R, I, M, L, B (0x00-0x4F).
// The rest are the program sequencer's and the system registers: IMASK, MODE1, PCSTKP ...
static constexpr bool plain_ureg(unsigned ureg) { return ureg < 0x50; }

// The handler for an instruction. _simple: it only computes and moves data. It cannot branch, touch the loop or PC
// stacks, the interrupt state or MODE1, or stop the core, so run() can execute it without its per-instruction checks.
// (It can still change an interrupt line, by what it reads or writes outside the core: see irq_changed.)
adsp21062_device::fast_op adsp21062_device::decode_fast(uint64_t op, bool &_simple, pm_args &_args) const
{
	const auto la = [&_args](int n, unsigned v) { _args.a[n] = leaf_arg(uint8_t(v)); };
	const unsigned top = unsigned(op >> 32) & 0xff80;	// as the opcode table has it: the top 9 bits of the instruction
	const int k = compute_kind(op_get_compute(op));
	const bool always = op_get_cond(op) == 0x1f;
	const fast_op old = m_sharc_fast[(op >> 39) & 0x1ff];
	if (k == CK_OTHER)
		_args.o = { compute_fn_of(op_get_compute(op)), {} };	// the function, then the bytes of the leaf handlers of this kind
	const auto lb = [&_args](int n, unsigned v) { _args.o.b[n] = leaf_arg(uint8_t(v)); };

	if ((top & 0xe000) == 0x2000)	// compute, dreg <-> DM, dreg <-> PM
	{
#define X(k) FOP_BB(fop_dm_pm, k)
		static const fast_op t[CK_COUNT][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP_BB(lop_dm_pm, k)
		static const fast_op leaf[CK_OTHER][2][2] = LOP_EACH_K(X);
#undef X
		_simple = true;
		if (k == CK_OTHER)
			return t[k][(op >> 44) & 1][(op >> 37) & 1];
		leaf_compute_args(_args, k, op_get_compute(op));
		la(LA_REG, (op >> 23) & 0xf);
		la(LA_I, op_get_pmi(op));
		la(LA_M, op_get_pmm(op));
		la(LA_REG2, (op >> 33) & 0xf);
		la(LA_I2, op_get_dmi(op));
		la(LA_M2, op_get_dmm(op));
		return leaf[k][(op >> 44) & 1][(op >> 37) & 1];
	}
	if ((top & 0xff00) == 0x0100)	// compute
	{
#define X(k) { FOP(fop_compute<k, false>), FOP(fop_compute<k, true>) }
		static const fast_op t[CK_COUNT][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP(lop_compute<k>)
		static const fast_op leaf[CK_OTHER] = LOP_EACH_K(X);
#undef X
		_simple = true;
		if (!always)
			return t[k][always];
		if (k == CK_OTHER)
			return &adsp21062_device::lop_compute_other;
		leaf_compute_args(_args, k, op_get_compute(op));
		return leaf[k];
	}
	if ((top & 0xe000) == 0x4000)	// compute, ureg <-> DM|PM, register modify
	{
#define X(k) { { FOP_BB(fop_ureg_dmpm, k, false, false), FOP_BB(fop_ureg_dmpm, k, false, true) }, { FOP_BB(fop_ureg_dmpm, k, true, false), FOP_BB(fop_ureg_dmpm, k, true, true) } }
		static const fast_op t[CK_COUNT][2][2][2][2] = FOP_EACH_K(X);
#undef X
		const unsigned ureg = (op >> 23) & 0xff;
		const bool store = (op >> 31) & 1;
#define X(k) { LOP_BB(lop_dreg_dmpm, k, false), LOP_BB(lop_dreg_dmpm, k, true) }
		static const fast_op leaf[CK_OTHER][2][2][2] = LOP_EACH_K(X);
#undef X
		_simple = store || plain_ureg(ureg);
		if (!always)
			return old;
		if (k != CK_OTHER && ureg < 0x10)
		{
			leaf_compute_args(_args, k, op_get_compute(op));
			la(LA_REG, ureg);
			la(LA_I, (op >> 41) & 0x7);
			la(LA_M, (op >> 38) & 0x7);
			return leaf[k][(top >> 12) & 1][(op >> 32) & 1][store];
		}
		return t[k][(top >> 12) & 1][(op >> 32) & 1][store][ureg < 0x10];
	}
	if ((top & 0xf000) == 0x6000)	// compute, dreg <-> DM|PM, immediate modify
	{
#define X(k) { FOP_BB(fop_immmod, k, false), FOP_BB(fop_immmod, k, true) }
		static const fast_op t[CK_COUNT][2][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) { LOP_BB(lop_immmod, k, false), LOP_BB(lop_immmod, k, true) }
		static const fast_op leaf[CK_OTHER][2][2][2] = LOP_EACH_K(X);
#undef X
		_simple = true;
		if (!always)
			return old;
		if (k == CK_OTHER)
		{
			static const fast_op other[2][2][2] = { LOP_BB(lop_immmod_other, false), LOP_BB(lop_immmod_other, true) };
			const uint32_t compute = op_get_compute(op);
			const unsigned dreg = (op >> 23) & 0xf;
			const bool store = (top >> 7) & 1;
			if (_args.o.compute == &adsp21062_device::compute_op_any || !compute_movable(compute) ||
				(!store && (compute_regs(compute) >> dreg & 1)))
				return t[k][(top >> 8) & 1][store][(op >> 38) & 1];
			lb(LB_REG, dreg);
			lb(LB_I, (op >> 41) & 0x7);
			lb(LB_M, unsigned(op_get_reladdr(op)));
			return other[(top >> 8) & 1][store][(op >> 38) & 1];
		}
		leaf_compute_args(_args, k, op_get_compute(op));
		la(LA_REG, (op >> 23) & 0xf);
		la(LA_I, (op >> 41) & 0x7);
		la(LA_M, unsigned(op_get_reladdr(op)));
		return leaf[k][(top >> 8) & 1][(top >> 7) & 1][(op >> 38) & 1];
	}
	if ((top & 0xf000) == 0x7000)	// compute, ureg -> ureg
	{
#define X(k) FOP_BB(fop_ureg2ureg, k)
		static const fast_op t[CK_COUNT][2][2] = FOP_EACH_K(X);
#undef X
#define X(k) LOP(lop_dreg2dreg<k>)
		static const fast_op leaf[CK_OTHER] = LOP_EACH_K(X);
#undef X
		const bool sd = op_get_ureg_src(op) < 0x10, dd = op_get_ureg_dst(op) < 0x10;
		_simple = plain_ureg(op_get_ureg_dst(op));
		if (op_get_cond_ureg(op) != 0x1f)
			return old;
		if (k == CK_OTHER || !sd || !dd)
			return t[k][sd][dd];
		leaf_compute_args(_args, k, op_get_compute(op));
		la(LA_REG, op_get_ureg_src(op));
		la(LA_I, op_get_ureg_dst(op));
		return leaf[k];
	}

	// the forms without a handler of their own: which of them are simple
	const unsigned ureg = (op >> 32) & 0xff;
	if ((top & 0xf000) == 0x8000 || (top & 0xf000) == 0x9000)	// immediate shift with dreg <-> DM|PM, immediate data -> DM|PM
		_simple = true;
	else if ((top & 0xe100) == 0xa000)	// ureg <- DM|PM, indirect
		_simple = plain_ureg(ureg);
	else if ((top & 0xe100) == 0xa100)	// ureg -> DM|PM, indirect
		_simple = true;
	else
		switch (top & 0xff00)
		{
			case 0x0000: _simple = (top & 0x80) == 0; break;	// NOP (not IDLE)
			case 0x0200: case 0x0400: _simple = true; break;	// immediate shift; compute and modify
			case 0x0f00: case 0x1000: case 0x1200: _simple = plain_ureg(ureg); break;	// ureg <- immediate, DM, PM
			case 0x1100: case 0x1300: _simple = true; break;	// ureg -> DM, PM
			case 0x1600: _simple = (top & 0x80) == 0; break;	// modify (not bit reverse)
			default: break;	// jumps, calls, returns, loops, stacks, system register bits
		}
	return old;
}

#undef FOP
#undef LOP
#undef LOP_BB
#undef LOP_EACH_K
#undef FOP_BB
#undef FOP_EACH_K

// A wait in a short loop. The firmware has three: while a tone fades out before the next one is set up (0x95D3:
// R0 = DM(0x2, I0), F0 = F1 - F0, IF LT JUMP 0x95D3), a like one at 0x896B, and while the flash is programmed word by
// word from the timer interrupt (0x9330: R0 = DM(0xC293), R0 = R0 OR R0, IF NE JUMP 0x9330). They go round for the
// rest of the slice, slice after slice, until an interrupt handler changes what they read.
//
// Here the instruction at 'pc' was a jump back as wait_jump has it, it has just been taken, and the next instruction
// is at its target. If the instructions in between only compute and read internal RAM into data registers, a pass
// changes nothing but the processor's own state, and that state alone decides what the next pass does: nothing
// outside the DSP changes during run(), and an interrupt that was not taken in one pass is not taken in the next. So
// when a pass ends in the very state it began in, every further pass of this slice does too. The whole passes that
// are left in the slice are then taken off the count; if the slice ends inside a pass, the instructions up to there
// run as ever.
void adsp21062_device::wait_loop(uint32_t pc)
{
	sharc_internal_state &c = *m_core;
	const uint32_t top = c.daddr, len = pc - top + 1;	// a pass: the instructions before the jump, and the jump
	if (top - 0x8000 >= 0x2000 || c.faddr != top + 1 || c.nfaddr != top + 2)
		return;
	for (uint32_t a = top; a != pc; ++a)
	{
		const uint64_t w = pmem[a - 0x8000].word;
		const bool dreg = ((w >> 32) & 0xf0) == 0;	// the register of a move is a data register
		if (((w >> 40) & 0xff) == 0x01)	// IF condition, compute
			continue;
		if ((w & 0xf100'0000'0000ULL) == 0xa000'0000'0000ULL && dreg && ram_addr(c.dag1.i[(w >> 41) & 7] + uint32_t(w)))	// ureg = DM(I + offset)
			continue;
		if (((w >> 40) & 0xff) == 0x10 && dreg && ram_addr(uint32_t(w)))	// ureg = DM(address)
			continue;
		return;
	}
	// the state after this pass against the state after the one before it, if that is what was kept
	const int icount = c.icount;
	c.icount = 0;	// the one thing that differs from pass to pass
	if (m_wait_pc == pc && m_wait_icount - icount == int(len) && std::memcmp(m_wait_core.room, &c, sizeof c) == 0)
	{
		const uint32_t left = uint32_t(icount) - 1;	// the instructions of the slice after this one
		c.icount = int(1 + left % len);
		m_wait_pc = 0;
		return;
	}
	std::memcpy(m_wait_core.room, &c, sizeof c);
	m_wait_pc = pc;
	m_wait_icount = icount;
	c.icount = icount;
}
