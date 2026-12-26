// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon HKIP read-only data protection
 *
 * Registers page ranges with the HHEE firmware at EL2 so that it can enforce
 * read-only protection on them from the hypervisor side.  Three kinds of
 * ranges are covered:
 *
 *  - hkip_register_ro()          kernel .rodata and .ro_after_init
 *  - hkip_register_ro_mod()      large page allocations owned by pmalloc
 *  - hkip_unregister_ro_mod()    undo the above before the range is writable
 *
 * The address-limit bitmaps (critdata.c in the vendor tree) are not ported:
 * they need hooks in entry.S, fork.c and process.c, and this SoC boots with
 * neither PAN nor UAO enabled, so those paths never run.
 */

#define pr_fmt(fmt) "hkip: " fmt

#include <linux/arm-smccc.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/module.h>

#include <linux/hisi/hisi_hhee.h>
#include <linux/hisi/hisi_hkip.h>

bool hhee_is_present(void)
{
	return hhee_check_enable() != HHEE_DISABLE;
}

/*
 * Called from hkip_hvc3/hkip_hvc4 when the firmware is not there: in that
 * case the hypercall has no meaning and the bitmap updates are done locally
 * so that the rest of the kernel keeps working.
 */
u32 hkip_hvc_dispatch(u32 fid, unsigned long x1, unsigned long x2,
		      unsigned long x3, unsigned long x4, unsigned long x5,
		      unsigned long x6)
{
	static DEFINE_SPINLOCK(lock);
	struct arm_smccc_res res;
	unsigned long flags;

	if (hhee_is_present()) {
		arm_smccc_hvc(fid, x1, x2, x3, x4, x5, x6, 0, &res);
		return res.a0;
	}

	switch (fid) {
	case HKIP_HVC_ROWM_SET_BIT: {
		u8 *bits = (u8 *)(uintptr_t)x1;

		bits += (x2 / 8);
		x2 %= 8;

		spin_lock_irqsave(&lock, flags);
		if (x3)
			*bits |= 1u << x2;
		else
			*bits &= ~(1u << x2);
		spin_unlock_irqrestore(&lock, flags);
		return 0;
	}
	}

	/* Positive, as in the vendor kernel: callers test for non-zero. */
	return ENOTSUPP;
}

static u32 hkip_hvc(u32 fid, unsigned long x1, unsigned long x2,
		    unsigned long x3, unsigned long x4, unsigned long x5,
		    unsigned long x6)
{
	struct arm_smccc_res res;

	if (hhee_is_present()) {
		arm_smccc_hvc(fid, x1, x2, x3, x4, x5, x6, 0, &res);
		return res.a0;
	}

	return hkip_hvc_dispatch(fid, x1, x2, x3, x4, x5, x6);
}

u32 hkip_hvc3(u32 fid, unsigned long x1, unsigned long x2)
{
	return hkip_hvc(fid, x1, x2, 0, 0, 0, 0);
}

u32 hkip_hvc4(u32 fid, unsigned long x1, unsigned long x2, unsigned long x3)
{
	return hkip_hvc(fid, x1, x2, x3, 0, 0, 0);
}

int hkip_register_ro(const void *base, size_t size)
{
	uintptr_t addr = (uintptr_t)base;

	BUG_ON((addr | size) & ~PAGE_MASK);

	if (hkip_hvc3(HKIP_HVC_RO_REGISTER, addr, size))
		return -ENOTSUPP;
	return 0;
}

int hkip_register_ro_mod(const void *base, size_t size)
{
	uintptr_t addr = (uintptr_t)base;

	BUG_ON((addr | size) & ~PAGE_MASK);

	if (hkip_hvc3(HKIP_HVC_RO_MOD_REGISTER, addr, size))
		return -ENOTSUPP;
	return 0;
}
EXPORT_SYMBOL_GPL(hkip_register_ro_mod);

int hkip_unregister_ro_mod(const void *base, size_t size)
{
	uintptr_t addr = (uintptr_t)base;

	BUG_ON((addr | size) & ~PAGE_MASK);

	if (hkip_hvc3(HKIP_HVC_RO_MOD_UNREGISTER, addr, size))
		return -ENOTSUPP;
	return 0;
}
EXPORT_SYMBOL_GPL(hkip_unregister_ro_mod);

MODULE_DESCRIPTION("HiSilicon HKIP read-only data protection");
MODULE_LICENSE("GPL");
