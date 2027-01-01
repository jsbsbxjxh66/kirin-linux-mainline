#include "psam_balong.h"

extern struct psam_device *g_psam_device;

void psam_help(void)
{
	pr_alert( "psam_ad_info\n");
	pr_alert( "psam_dump_ad_info\n");

	pr_alert( "********\n");
	pr_alert( "ad0 virtual addr  0x%x\n",g_psam_device->adq0_info.vir_addr);

	pr_alert( "ad0 physical addr 0x%llx\n",g_psam_device->hal->get_ad0_base());
	pr_alert( "ad0 lenth is %d\n",  	 g_psam_device->desc_num[0]);
	pr_alert( "ad0 read index is %d\n",  readl(g_psam_device->regs + HI_PSAM_ADQ0_RPTR_OFFSET));
	pr_alert( "ad0 write index is %d\n", readl(g_psam_device->regs + HI_PSAM_ADQ0_WPTR_OFFSET));

	pr_alert( "ad1 virtual addr  0x%x\n",g_psam_device->adq1_info.vir_addr);

	pr_alert( "ad1 physical addr 0x%llx\n",g_psam_device->hal->get_ad1_base());
	pr_alert( "ad1 lenth is %d\n",  	 g_psam_device->desc_num[1]);
	pr_alert( "ad1 read index is %d\n",  readl(g_psam_device->regs + HI_PSAM_ADQ1_RPTR_OFFSET));
	pr_alert( "ad1 write index is %d\n\n", readl(g_psam_device->regs + HI_PSAM_ADQ1_WPTR_OFFSET));

	pr_alert( "********ipf rd status\n");
	pr_alert( "get_rd_num_times		%d\n", ((struct ipf_debug*)(g_psam_device->ipf_deb))->get_rd_num_times);
	pr_alert( "get_rd_times			%d\n", ((struct ipf_debug*)(g_psam_device->ipf_deb))->get_rd_times);
	pr_alert( "dlrd short cnt %d\n",((struct ipf_debug*)(g_psam_device->ipf_deb))->get_rd_cnt[0]);
	pr_alert( "dlrd long cnt  %d\n",((struct ipf_debug*)(g_psam_device->ipf_deb))->get_rd_cnt[1]);
    pr_alert( "free ad numbers:  %d\n", g_psam_device->debug.adq_free_cnt);

	pr_alert( "*******\n");
	pr_alert( "adq0 empty count %d\n",g_psam_device->debug.adq0_epty_int1);
	pr_alert( "adq1 empty count %d\n",g_psam_device->debug.adq1_epty_int1);
	pr_alert( "upoverflow count %d\n",g_psam_device->debug.lbdq_upoverflow);
	pr_alert( "lbdq_full count %d\n",g_psam_device->debug.lbdq_full);
	pr_alert( "lbdq_empty count %d\n\n",g_psam_device->debug.lbdq_empty);

	pr_alert( "********\n");
	pr_alert( "call get_dlad_num cnt is: %d\n\n",g_psam_device->debug.get_dlad_num);

	pr_alert( "adq0 success count %d\n",g_psam_device->debug.cfg_dl_ad_succ[0]);
	pr_alert( "get_dlad0_num NULL %d\n",g_psam_device->debug.cfg_get_ad_para_null[0]);
	pr_alert( "ad0 desc NULL %d\n",g_psam_device->debug.dlad_desc_null[0]);
	pr_alert( "adq0 outpointer null %d\n\n",g_psam_device->debug.dlad_outptr_err[0]);

	pr_alert( "adq1 success count %d\n",g_psam_device->debug.cfg_dl_ad_succ[1]);
	pr_alert( "get_dlad0_num NULL %d\n",g_psam_device->debug.cfg_get_ad_para_null[1]);
	pr_alert( "ad1 desc NULL %d\n",g_psam_device->debug.dlad_desc_null[1]);
	pr_alert( "adq1 outpointer null %d\n\n",g_psam_device->debug.dlad_outptr_err[1]);

	pr_alert( "ad wrong type %d\n",g_psam_device->debug.dlad_type_err);
	pr_alert( "ad ount error %d\n",g_psam_device->debug.cfg_dlad_num_err);
	pr_alert( "scr ad error %d\n",g_psam_device->debug.scr_ad_addr_exc);
}

int psam_ad_info( unsigned int ad_type, unsigned int adq_ptr);
int psam_ad_info( unsigned int ad_type, unsigned int adq_ptr)
{
    if(adq_ptr >= PSAM_DLAD1_DESC_SIZE)
    {
        return -1;
    }

 	pr_alert( "===========DL AD%d Info==========\n",ad_type);
 	pr_alert( "AD pos:             %d\n",adq_ptr);
    pr_alert( "************************\n");
    return 0;
}

int psam_dump_ad_info(unsigned int ad_type);
int psam_dump_ad_info(unsigned int ad_type)
{
    unsigned int i;

    for(i = 0;i < PSAM_DLAD1_DESC_SIZE;i++)
    {
        psam_ad_info(i, ad_type);
    }

    return 0;
}

EXPORT_SYMBOL(psam_help);

