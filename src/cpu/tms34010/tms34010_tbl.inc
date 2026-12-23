// license:BSD-3-Clause
// copyright-holders:Alex Pasadyn,Zsolt Vasvari
/*** TMS34010: Portable TMS34010 emulator ***********************************

    Copyright Alex Pasadyn/Zsolt Vasvari

    Opcode Table

*****************************************************************************/

// 34010 Opcode Table
static const tms34010_opcode_fn s_opcode_table[65536 >> 4] =
{
	// 0x0000 0x0010 0x0020 0x0030 ... 0x00f0
	op_unimpl,     op_unimpl,     op_rev_a,      op_rev_b,      op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0x0100
	op_emu,        op_unimpl,     op_exgpc_a,    op_exgpc_b,    op_getpc_a,    op_getpc_b,    op_jump_a,     op_jump_b,
	op_getst_a,    op_getst_b,    op_putst_a,    op_putst_b,    op_popst,      op_unimpl,     op_pushst,     op_unimpl,
	// 0x0200
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0300
	op_nop,        op_unimpl,     op_clrc,       op_unimpl,     op_movb_aa,    op_unimpl,     op_dint,       op_unimpl,
	op_abs_a,      op_abs_b,      op_neg_a,      op_neg_b,      op_negb_a,     op_negb_b,     op_not_a,      op_not_b,
	// 0x0400
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0500
	op_sext0_a,    op_sext0_b,    op_zext0_a,    op_zext0_b,    op_setf0,      op_setf0,      op_setf0,      op_setf0,
	op_move0_ra_a, op_move0_ra_b, op_move0_ar_a, op_move0_ar_b, op_move0_aa,   op_unimpl,     op_movb_ra_a,  op_movb_ra_b,
	// 0x0600
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0x0700
	op_sext1_a,    op_sext1_b,    op_zext1_a,    op_zext1_b,    op_setf1,      op_setf1,      op_setf1,      op_setf1,
	op_move1_ra_a, op_move1_ra_b, op_move1_ar_a, op_move1_ar_b, op_move1_aa,   op_unimpl,     op_movb_ar_a,  op_movb_ar_b,
	// 0x0800
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0900
	op_trap,       op_trap,       op_call_a,     op_call_b,     op_reti,       op_unimpl,     op_rets,       op_rets,
	op_mmtm_a,     op_mmtm_b,     op_mmfm_a,     op_mmfm_b,     op_movi_w_a,   op_movi_w_b,   op_movi_l_a,   op_movi_l_b,
	// 0x0a00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0b00
	op_addi_w_a,   op_addi_w_b,   op_addi_l_a,   op_addi_l_b,   op_cmpi_w_a,   op_cmpi_w_b,   op_cmpi_l_a,   op_cmpi_l_b,
	op_andi_a,     op_andi_b,     op_ori_a,      op_ori_b,      op_xori_a,     op_xori_b,     op_subi_w_a,   op_subi_w_b,
	// 0x0c00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0d00
	op_subi_l_a,   op_subi_l_b,   op_unimpl,     op_callr,      op_unimpl,     op_calla,      op_eint,       op_unimpl,
	op_dsj_a,      op_dsj_b,      op_dsjeq_a,    op_dsjeq_b,    op_dsjne_a,    op_dsjne_b,    op_setc,       op_unimpl,
	// 0x0e00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x0f00
	op_pixblt_l_l, op_unimpl,     op_pixblt_l_xy,op_unimpl,     op_pixblt_xy_l,op_unimpl,     op_pixblt_xy_xy,op_unimpl,
	op_pixblt_b_l, op_unimpl,     op_pixblt_b_xy,op_unimpl,     op_fill_l,     op_unimpl,     op_fill_xy,    op_unimpl,
	// 0x1000
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	// 0x1100
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	// 0x1200
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	// 0x1300
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,     op_addk_a,     op_addk_b,
	// 0x1400
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	// 0x1500
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	// 0x1600
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	// 0x1700
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,     op_subk_a,     op_subk_b,
	// 0x1800
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	// 0x1900
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	// 0x1a00
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	// 0x1b00
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,     op_movk_a,     op_movk_b,
	// 0x1c00
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	// 0x1d00
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	// 0x1e00
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	// 0x1f00
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,   op_btst_k_a,   op_btst_k_b,
	// 0x2000
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	// 0x2100
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	// 0x2200
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	// 0x2300
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,    op_sla_k_a,    op_sla_k_b,
	// 0x2400
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	// 0x2500
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	// 0x2600
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	// 0x2700
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,    op_sll_k_a,    op_sll_k_b,
	// 0x2800
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	// 0x2900
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	// 0x2a00
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	// 0x2b00
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,    op_sra_k_a,    op_sra_k_b,
	// 0x2c00
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	// 0x2d00
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	// 0x2e00
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	// 0x2f00
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,    op_srl_k_a,    op_srl_k_b,
	// 0x3000
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	// 0x3100
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	// 0x3200
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	// 0x3300
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,     op_rl_k_a,     op_rl_k_b,
	// 0x3400
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x3500
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x3600
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x3700
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x3800
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3900
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3a00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3b00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3c00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3d00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3e00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x3f00
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,     op_dsjs_a,     op_dsjs_b,
	// 0x4000
	op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,
	op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,
	// 0x4100
	op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,
	op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,      op_add_a,      op_add_b,
	// 0x4200
	op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,
	op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,
	// 0x4300
	op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,
	op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,     op_addc_a,     op_addc_b,
	// 0x4400
	op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,
	op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,
	// 0x4500
	op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,
	op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,      op_sub_a,      op_sub_b,
	// 0x4600
	op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,
	op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,
	// 0x4700
	op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,
	op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,     op_subb_a,     op_subb_b,
	// 0x4800
	op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,
	op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,
	// 0x4900
	op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,
	op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,      op_cmp_a,      op_cmp_b,
	// 0x4a00
	op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,
	op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,
	// 0x4b00
	op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,
	op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,   op_btst_r_a,   op_btst_r_b,
	// 0x4c00
	op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,
	op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,
	// 0x4d00
	op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,
	op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,  op_move_rr_a,  op_move_rr_b,
	// 0x4e00
	op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx,
	op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx,
	// 0x4f00
	op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx,
	op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx, op_move_rr_ax, op_move_rr_bx,
	// 0x5000
	op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,
	op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,
	// 0x5100
	op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,
	op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,      op_and_a,      op_and_b,
	// 0x5200
	op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,
	op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,
	// 0x5300
	op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,
	op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,     op_andn_a,     op_andn_b,
	// 0x5400
	op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,
	op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,
	// 0x5500
	op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,
	op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,       op_or_a,       op_or_b,
	// 0x5600
	op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,
	op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,
	// 0x5700
	op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,
	op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,      op_xor_a,      op_xor_b,
	// 0x5800
	op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,
	op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,
	// 0x5900
	op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,
	op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,     op_divs_a,     op_divs_b,
	// 0x5a00
	op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,
	op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,
	// 0x5b00
	op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,
	op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,     op_divu_a,     op_divu_b,
	// 0x5c00
	op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,
	op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,
	// 0x5d00
	op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,
	op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,     op_mpys_a,     op_mpys_b,
	// 0x5e00
	op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,
	op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,
	// 0x5f00
	op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,
	op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,     op_mpyu_a,     op_mpyu_b,
	// 0x6000
	op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,
	op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,
	// 0x6100
	op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,
	op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,    op_sla_r_a,    op_sla_r_b,
	// 0x6200
	op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,
	op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,
	// 0x6300
	op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,
	op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,    op_sll_r_a,    op_sll_r_b,
	// 0x6400
	op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,
	op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,
	// 0x6500
	op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,
	op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,    op_sra_r_a,    op_sra_r_b,
	// 0x6600
	op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,
	op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,
	// 0x6700
	op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,
	op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,    op_srl_r_a,    op_srl_r_b,
	// 0x6800
	op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,
	op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,
	// 0x6900
	op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,
	op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,     op_rl_r_a,     op_rl_r_b,
	// 0x6a00
	op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,
	op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,
	// 0x6b00
	op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,
	op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,      op_lmo_a,      op_lmo_b,
	// 0x6c00
	op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,
	op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,
	// 0x6d00
	op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,
	op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,     op_mods_a,     op_mods_b,
	// 0x6e00
	op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,
	op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,
	// 0x6f00
	op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,
	op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,     op_modu_a,     op_modu_b,
	// 0x7000
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7100
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7200
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7300
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7400
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7500
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7600
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7700
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7800
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7900
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7a00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7b00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7c00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7d00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7e00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x7f00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x8000
	op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b,
	op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b,
	// 0x8100
	op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b,
	op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b, op_move0_rn_a, op_move0_rn_b,
	// 0x8200
	op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b,
	op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b,
	// 0x8300
	op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b,
	op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b, op_move1_rn_a, op_move1_rn_b,
	// 0x8400
	op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b,
	op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b,
	// 0x8500
	op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b,
	op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b, op_move0_nr_a, op_move0_nr_b,
	// 0x8600
	op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b,
	op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b,
	// 0x8700
	op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b,
	op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b, op_move1_nr_a, op_move1_nr_b,
	// 0x8800
	op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b,
	op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b,
	// 0x8900
	op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b,
	op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b, op_move0_nn_a, op_move0_nn_b,
	// 0x8a00
	op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b,
	op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b,
	// 0x8b00
	op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b,
	op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b, op_move1_nn_a, op_move1_nn_b,
	// 0x8c00
	op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,
	op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,
	// 0x8d00
	op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,
	op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,  op_movb_rn_a,  op_movb_rn_b,
	// 0x8e00
	op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,
	op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,
	// 0x8f00
	op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,
	op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,  op_movb_nr_a,  op_movb_nr_b,
	// 0x9000
	op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,
	op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,
	// 0x9100
	op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,
	op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,   op_move0_r_ni_a,   op_move0_r_ni_b,
	// 0x9200
	op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,
	op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,
	// 0x9300
	op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,
	op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,   op_move1_r_ni_a,   op_move1_r_ni_b,
	// 0x9400
	op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,
	op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,
	// 0x9500
	op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,
	op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,   op_move0_ni_r_a,   op_move0_ni_r_b,
	// 0x9600
	op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,
	op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,
	// 0x9700
	op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,
	op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,   op_move1_ni_r_a,   op_move1_ni_r_b,
	// 0x9800
	op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,
	op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,
	// 0x9900
	op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,
	op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,  op_move0_ni_ni_a,  op_move0_ni_ni_b,
	// 0x9a00
	op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,
	op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,
	// 0x9b00
	op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,
	op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,  op_move1_ni_ni_a,  op_move1_ni_ni_b,
	// 0x9c00
	op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,
	op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,
	// 0x9d00
	op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,
	op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,  op_movb_nn_a,  op_movb_nn_b,
	// 0x9e00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0x9f00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xa000
	op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,
	op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,
	// 0xa100
	op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,
	op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,   op_move0_r_dn_a,   op_move0_r_dn_b,
	// 0xa200
	op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,
	op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,
	// 0xa300
	op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,
	op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,   op_move1_r_dn_a,   op_move1_r_dn_b,
	// 0xa400
	op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,
	op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,
	// 0xa500
	op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,
	op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,   op_move0_dn_r_a,   op_move0_dn_r_b,
	// 0xa600
	op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,
	op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,
	// 0xa700
	op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,
	op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,   op_move1_dn_r_a,   op_move1_dn_r_b,
	// 0xa800
	op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,
	op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,
	// 0xa900
	op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,
	op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,  op_move0_dn_dn_a,  op_move0_dn_dn_b,
	// 0xaa00
	op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,
	op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,
	// 0xab00
	op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,
	op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,  op_move1_dn_dn_a,  op_move1_dn_dn_b,
	// 0xac00
	op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,
	op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,
	// 0xad00
	op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,
	op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,    op_movb_r_no_a,    op_movb_r_no_b,
	// 0xae00
	op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,
	op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,
	// 0xaf00
	op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,
	op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,    op_movb_no_r_a,    op_movb_no_r_b,
	// 0xb000
	op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,
	op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,
	// 0xb100
	op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,
	op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,   op_move0_r_no_a,   op_move0_r_no_b,
	// 0xb200
	op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,
	op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,
	// 0xb300
	op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,
	op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,   op_move1_r_no_a,   op_move1_r_no_b,
	// 0xb400
	op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,
	op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,
	// 0xb500
	op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,
	op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,   op_move0_no_r_a,   op_move0_no_r_b,
	// 0xb600
	op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,
	op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,
	// 0xb700
	op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,
	op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,   op_move1_no_r_a,   op_move1_no_r_b,
	// 0xb800
	op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,
	op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,
	// 0xb900
	op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,
	op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,  op_move0_no_no_a,  op_move0_no_no_b,
	// 0xba00
	op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,
	op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,
	// 0xbb00
	op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,
	op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,  op_move1_no_no_a,  op_move1_no_no_b,
	// 0xbc00
	op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,
	op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,
	// 0xbd00
	op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,
	op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,   op_movb_no_no_a,   op_movb_no_no_b,
	// 0xbe00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xbf00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xc000
	op_j_UC_0,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,
	op_j_UC_8,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,     op_j_UC_x,
	// 0xc100
	op_j_P_0,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,
	op_j_P_8,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,      op_j_P_x,
	// 0xc200
	op_j_LS_0,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,
	op_j_LS_8,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,     op_j_LS_x,
	// 0xc300
	op_j_HI_0,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,
	op_j_HI_8,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,     op_j_HI_x,
	// 0xc400
	op_j_LT_0,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,
	op_j_LT_8,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,     op_j_LT_x,
	// 0xc500
	op_j_GE_0,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,
	op_j_GE_8,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,     op_j_GE_x,
	// 0xc600
	op_j_LE_0,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,
	op_j_LE_8,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,     op_j_LE_x,
	// 0xc700
	op_j_GT_0,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,
	op_j_GT_8,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,     op_j_GT_x,
	// 0xc800
	op_j_C_0,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,
	op_j_C_8,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,      op_j_C_x,
	// 0xc900
	op_j_NC_0,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,
	op_j_NC_8,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,     op_j_NC_x,
	// 0xca00
	op_j_EQ_0,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,
	op_j_EQ_8,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,     op_j_EQ_x,
	// 0xcb00
	op_j_NE_0,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,
	op_j_NE_8,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,     op_j_NE_x,
	// 0xcc00
	op_j_V_0,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,
	op_j_V_8,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,      op_j_V_x,
	// 0xcd00
	op_j_NV_0,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,
	op_j_NV_8,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,     op_j_NV_x,
	// 0xce00
	op_j_N_0,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,
	op_j_N_8,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,      op_j_N_x,
	// 0xcf00
	op_j_NN_0,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,
	op_j_NN_8,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,     op_j_NN_x,
	// 0xd000
	op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,
	op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,
	// 0xd100
	op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,
	op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,  op_move0_no_ni_a,  op_move0_no_ni_b,
	// 0xd200
	op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,
	op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,
	// 0xd300
	op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,
	op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,  op_move1_no_ni_a,  op_move1_no_ni_b,
	// 0xd400
	op_move0_a_ni_a,op_move0_a_ni_b,op_unimpl,   op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xd500
	op_exgf0_a,    op_exgf0_b,    op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xd600
	op_move1_a_ni_a,op_move1_a_ni_b,op_unimpl,   op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xd700
	op_exgf1_a,    op_exgf1_b,    op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xd800
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xd900
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xda00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xdb00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xdc00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xdd00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xde00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xdf00
	op_unimpl,     op_line,       op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_line,       op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xe000
	op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,
	op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,
	// 0xe100
	op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,
	op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,   op_add_xy_a,   op_add_xy_b,
	// 0xe200
	op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,
	op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,
	// 0xe300
	op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,
	op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,   op_sub_xy_a,   op_sub_xy_b,
	// 0xe400
	op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,
	op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,
	// 0xe500
	op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,
	op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,   op_cmp_xy_a,   op_cmp_xy_b,
	// 0xe600
	op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,
	op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,
	// 0xe700
	op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,
	op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,      op_cpw_a,      op_cpw_b,
	// 0xe800
	op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,
	op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,
	// 0xe900
	op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,
	op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,    op_cvxyl_a,    op_cvxyl_b,
	// 0xea00
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xeb00
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,     op_unimpl,
	// 0xec00
	op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,
	op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,
	// 0xed00
	op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,
	op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,     op_movx_a,     op_movx_b,
	// 0xee00
	op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,
	op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,
	// 0xef00
	op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,
	op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,     op_movy_a,     op_movy_b,
	// 0xf000
	op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,
	op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,
	// 0xf100
	op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,
	op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,    op_pixt_rixy_a,    op_pixt_rixy_b,
	// 0xf200
	op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,
	op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,
	// 0xf300
	op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,
	op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,    op_pixt_ixyr_a,    op_pixt_ixyr_b,
	// 0xf400
	op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,
	op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,
	// 0xf500
	op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,
	op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,  op_pixt_ixyixy_a,  op_pixt_ixyixy_b,
	// 0xf600
	op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,
	op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,
	// 0xf700
	op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,
	op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,     op_drav_a,     op_drav_b,
	// 0xf800
	op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,
	op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,
	// 0xf900
	op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,
	op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,  op_pixt_ri_a,  op_pixt_ri_b,
	// 0xfa00
	op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,
	op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,
	// 0xfb00
	op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,
	op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,  op_pixt_ir_a,  op_pixt_ir_b,
	// 0xfc00
	op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,
	op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,
	// 0xfd00
	op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,
	op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,  op_pixt_ii_a,  op_pixt_ii_b,
	// 0xfe00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	// 0xff00
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop,
	op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,      op_illop,    op_illop
};

