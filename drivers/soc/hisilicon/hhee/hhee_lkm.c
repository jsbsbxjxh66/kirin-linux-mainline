// SPDX-License-Identifier: GPL-2.0-only
/*
 * HiSilicon HHEE loadable kernel module text notification
 *
 * HHEE at EL2 hardens kernel page-table writes by setting PXNTable on
 * table descriptors that do not cover already-authorized executable memory.
 * The ARM64 module allocator creates fresh vmalloc page tables after boot,
 * so HHEE sets PXNTable on the module's PGD/PUD entry and module text
 * cannot execute at EL1 even though the leaf PTE has PXN=0.
 *
 * The vendor Android kernel clears this through HHEE_LKM_UPDATE with the
 * clarify token obtained from HHEE_HVC_TOKEN.  HHEE only hands out the
 * token very early, before any other HHEE service has initialized its
 * per-CPU system-register state, so the token must be fetched before the
 * HHEE platform driver issues its first LOGBUF/IRQ HVC.  Everything here
 * lives in the board HHEE driver; no core kernel file is modified.
 */

#define pr_fmt(fmt) "hhee-lkm: " fmt

#include <linux/arm-smccc.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>

#include <linux/hisi/hisi_hhee.h>

static unsigned long hhee_lkm_token;
static bool hkip_mod_reg;
static bool hhee_lkm_ready;

static void __init hhee_lkm_get_token(const char *when)
{
	struct arm_smccc_res res;

	if (hhee_check_enable() != HHEE_ENABLE)
		return;

	arm_smccc_hvc(HHEE_HVC_TOKEN, 0, 0, 0, 0, 0, 0, 0, &res);
	pr_info("%s HHEE_HVC_TOKEN -> a0=0x%lx a1=0x%lx\n", when,
		(unsigned long)res.a0, (unsigned long)res.a1);

	if (res.a0 == 0 && res.a1) {
		hhee_lkm_token = res.a1;
		hhee_lkm_ready = true;
	}
}

/* Must run before the HHEE driver's first HVC (device_initcall). */
static int __init hhee_lkm_token_init(void)
{
	hhee_lkm_get_token("subsys_initcall");
	return 0;
}
subsys_initcall(hhee_lkm_token_init);

static void __init hhee_hvc_probe(const char *when)
{
	struct arm_smccc_res res;
	static const struct { const char *name; u32 fid; } probes[] = {
		{ "VERSION",          HHEE_HVC_VERSION },
		{ "RET_STAGE2_INFO",  HHEE_RETURN_STAGE2_INFO },
		{ "HCR_EL2",          HHEE_HCR_EL2 },
		{ "VTTBR_EL2",        HHEE_VTTBR_EL2 },
		{ "LOGBUF_INFO",      HHEE_LOGBUF_INFO },
	};
	unsigned int i;

	if (hhee_check_enable() != HHEE_ENABLE)
		return;

	for (i = 0; i < ARRAY_SIZE(probes); i++) {
		arm_smccc_hvc(probes[i].fid, 0, 0, 0, 0, 0, 0, 0, &res);
		pr_info("%s %s(0x%x) -> 0x%lx 0x%lx 0x%lx\n", when,
			probes[i].name, probes[i].fid,
			(unsigned long)res.a0, (unsigned long)res.a1,
			(unsigned long)res.a2);
	}
}

/*
 * Report a range that EL1 must be able to execute over to HHEE at EL2.  HHEE
 * sets PXNTable on the page tables that do not cover firmware-authorized
 * executable memory, so every runtime-created text mapping (module text, and
 * the per-program BPF JIT text in the vmalloc execmem area) has to be
 * clarified once its final permissions are in place.  No-op unless the token
 * was obtained at subsys_initcall.
 */
void hhee_lkm_update_range(void *base, unsigned long size)
{
	struct arm_smccc_res res;

	if (!base || !size)
		return;

	if (!hhee_lkm_ready) {
		pr_warn_once("no clarify token: 0x%lx..0x%lx not reported to HHEE\n",
			     (unsigned long)base, (unsigned long)base + size);
		return;
	}

	arm_smccc_hvc(HHEE_LKM_UPDATE, (unsigned long)base, size,
		      hhee_lkm_token, 0, 0, 0, 0, &res);

	pr_info("HHEE_LKM_UPDATE(0x%016lx, 0x%lx, token=0x%lx) -> a0=0x%lx a1=0x%lx a2=0x%lx a3=0x%lx\n",
		(unsigned long)base, size, hhee_lkm_token,
		(unsigned long)res.a0, (unsigned long)res.a1,
		(unsigned long)res.a2, (unsigned long)res.a3);

	if (res.a0)
		pr_warn("HHEE_LKM_UPDATE(0x%016lx, 0x%lx) rejected: a0=0x%lx\n",
			(unsigned long)base, size, (unsigned long)res.a0);
}
EXPORT_SYMBOL_GPL(hhee_lkm_update_range);

static void hhee_lkm_update(const struct module_memory *mem)
{
	if (!mem->base || !mem->size)
		return;

	hhee_lkm_update_range(mem->base, mem->size);
}

static void hhee_lkm_update_all(struct module *mod)
{
	hhee_lkm_update(&mod->mem[MOD_TEXT]);
	hhee_lkm_update(&mod->mem[MOD_INIT_TEXT]);
}

static int __init hkip_mod_setup(char *arg)
{
	return kstrtobool(arg, &hkip_mod_reg);
}
early_param("hi3670_hkip_mod", hkip_mod_setup);

static void hkip_register_module_range(const struct module_memory *mem)
{
	struct arm_smccc_res res;

	if (!mem->base || !mem->size)
		return;

	arm_smccc_hvc(HKIP_HVC_RO_MOD_REGISTER, (unsigned long)mem->base,
		      mem->size, 0, 0, 0, 0, 0, &res);
	pr_info("HKIP_RO_MOD_REGISTER(0x%016lx, 0x%x) -> a0=0x%lx a1=0x%lx\n",
		(unsigned long)mem->base, mem->size,
		(unsigned long)res.a0, (unsigned long)res.a1);
}

static int hhee_lkm_notifier(struct notifier_block *nb, unsigned long val,
			     void *data)
{
	struct module *mod = data;

	if (!hhee_lkm_ready)
		return NOTIFY_DONE;

	switch (val) {
	case MODULE_STATE_COMING:
		/*
		 * complete_formation() has already applied the final
		 * permissions to the module text by the time this fires.
		 */
		if (hkip_mod_reg) {
			for_class_mod_mem_type(type, text) {
				if (mod->mem[type].size)
					hkip_register_module_range(&mod->mem[type]);
			}
		}
		hhee_lkm_update_all(mod);
		break;
	default:
		/*
		 * HHEE_LKM_UPDATE has no counterpart for releasing the range:
		 * HKIP_HVC_RO_MOD_UNREGISTER (0xC6001033) undoes the separate
		 * HKIP read-only registration, not this one.  The vendor kernel
		 * does not undo it either.
		 */
		break;
	}

	return NOTIFY_DONE;
}

static struct notifier_block hhee_lkm_nb = {
	.notifier_call = hhee_lkm_notifier,
};

static int __init hhee_lkm_init(void)
{
	int ret;

	if (!hhee_lkm_ready)
		hhee_lkm_get_token("late_initcall");

	hhee_hvc_probe("late_initcall");

	if (!hhee_lkm_ready) {
		pr_info("HHEE module text notification is off (token=0x%lx)\n",
			hhee_lkm_token);
		return 0;
	}

	ret = register_module_notifier(&hhee_lkm_nb);
	if (ret) {
		pr_err("failed to register module notifier: %d\n", ret);
		hhee_lkm_ready = false;
		return ret;
	}

	pr_info("HHEE module text notification ready (token=0x%lx)\n",
		hhee_lkm_token);
	return 0;
}
late_initcall(hhee_lkm_init);

MODULE_DESCRIPTION("HiSilicon HHEE module text notification");
MODULE_LICENSE("GPL");
