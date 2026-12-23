// license:BSD-3-Clause
// copyright-holders:Alex Pasadyn,Zsolt Vasvari
/***************************************************************************

    TMS34010: Portable Texas Instruments TMS34010 emulator

    Copyright Alex Pasadyn/Zsolt Vasvari
    Parts based on code by Aaron Giles

***************************************************************************/



/***************************************************************************
    FIELD WRITE FUNCTIONS
***************************************************************************/

static void wfield_01(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x01,16);
}

static void wfield_02(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x03,15);
}

static void wfield_03(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x07,14);
}

static void wfield_04(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x0f,13);
}

static void wfield_05(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x1f,12);
}

static void wfield_06(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x3f,11);
}

static void wfield_07(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x7f,10);
}

static void wfield_08(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_8();
}

static void wfield_09(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x1ff,8);
}

static void wfield_10(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x3ff,7);
}

static void wfield_11(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x7ff,6);
}

static void wfield_12(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0xfff,5);
}

static void wfield_13(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x1fff,4);
}

static void wfield_14(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x3fff,3);
}

static void wfield_15(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x7fff,2);
}

static void wfield_16(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	if (offset & 0x0f)
	{
		WFIELDMAC(0xffff,1);
	}
	else
	{
		TMS34010_WRMEM_WORD(offset,data);
	}
}

static void wfield_17(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC(0x1ffff,0);
}

static void wfield_18(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x3ffff,15);
}

static void wfield_19(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x7ffff,14);
}

static void wfield_20(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0xfffff,13);
}

static void wfield_21(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x1fffff,12);
}

static void wfield_22(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x3fffff,11);
}

static void wfield_23(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x7fffff,10);
}

static void wfield_24(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0xffffff,9);
}

static void wfield_25(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x1ffffff,8);
}

static void wfield_26(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x3ffffff,7);
}

static void wfield_27(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x7ffffff,6);
}

static void wfield_28(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0xfffffff,5);
}

static void wfield_29(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x1fffffff,4);
}

static void wfield_30(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x3fffffff,3);
}

static void wfield_31(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_BIG(0x7fffffff,2);
}

static void wfield_32(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
	WFIELDMAC_32();
}


static const tms34010_wfield_fn s_wfield_functions[32] =
{
	wfield_32, wfield_01, wfield_02, wfield_03, wfield_04, wfield_05,
	wfield_06, wfield_07, wfield_08, wfield_09, wfield_10, wfield_11,
	wfield_12, wfield_13, wfield_14, wfield_15, wfield_16, wfield_17,
	wfield_18, wfield_19, wfield_20, wfield_21, wfield_22, wfield_23,
	wfield_24, wfield_25, wfield_26, wfield_27, wfield_28, wfield_29,
	wfield_30, wfield_31
};



/***************************************************************************
    FIELD READ FUNCTIONS (ZERO-EXTEND)
***************************************************************************/

static uint32_t rfield_z_01(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x01,16);
	return ret;
}

static uint32_t rfield_z_02(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x03,15);
	return ret;
}

static uint32_t rfield_z_03(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x07,14);
	return ret;
}

static uint32_t rfield_z_04(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x0f,13);
	return ret;
}

static uint32_t rfield_z_05(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1f,12);
	return ret;
}

static uint32_t rfield_z_06(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3f,11);
	return ret;
}

static uint32_t rfield_z_07(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7f,10);
	return ret;
}

static uint32_t rfield_z_08(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_8();
	return ret;
}

static uint32_t rfield_z_09(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1ff,8);
	return ret;
}

static uint32_t rfield_z_10(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3ff,7);
	return ret;
}

static uint32_t rfield_z_11(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7ff,6);
	return ret;
}

static uint32_t rfield_z_12(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0xfff,5);
	return ret;
}

static uint32_t rfield_z_13(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1fff,4);
	return ret;
}

static uint32_t rfield_z_14(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3fff,3);
	return ret;
}

static uint32_t rfield_z_15(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7fff,2);
	return ret;
}

static uint32_t rfield_z_16(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	if (offset & 0x0f)
	{
		RFIELDMAC(0xffff,1);
	}

	else
		ret = TMS34010_RDMEM_WORD(offset);
	return ret;
}

static uint32_t rfield_z_17(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1ffff,0);
	return ret;
}

static uint32_t rfield_z_18(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3ffff,15);
	return ret;
}

static uint32_t rfield_z_19(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7ffff,14);
	return ret;
}

static uint32_t rfield_z_20(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xfffff,13);
	return ret;
}

static uint32_t rfield_z_21(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1fffff,12);
	return ret;
}

static uint32_t rfield_z_22(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3fffff,11);
	return ret;
}

static uint32_t rfield_z_23(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7fffff,10);
	return ret;
}

static uint32_t rfield_z_24(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xffffff,9);
	return ret;
}

static uint32_t rfield_z_25(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1ffffff,8);
	return ret;
}

static uint32_t rfield_z_26(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3ffffff,7);
	return ret;
}

static uint32_t rfield_z_27(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7ffffff,6);
	return ret;
}

static uint32_t rfield_z_28(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xfffffff,5);
	return ret;
}

static uint32_t rfield_z_29(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1fffffff,4);
	return ret;
}

static uint32_t rfield_z_30(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3fffffff,3);
	return ret;
}

static uint32_t rfield_z_31(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7fffffff,2);
	return ret;
}

static uint32_t rfield_32(tms34010_t *cpu, uint32_t offset)
{
	RFIELDMAC_32();
}


/***************************************************************************
    FIELD READ FUNCTIONS (SIGN-EXTEND)
***************************************************************************/

static uint32_t rfield_s_01(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x01,16);
	return tms_sext(ret, 1);
}

static uint32_t rfield_s_02(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x03,15);
	return tms_sext(ret, 2);
}

static uint32_t rfield_s_03(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x07,14);
	return tms_sext(ret, 3);
}

static uint32_t rfield_s_04(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x0f,13);
	return tms_sext(ret, 4);
}

static uint32_t rfield_s_05(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1f,12);
	return tms_sext(ret, 5);
}

static uint32_t rfield_s_06(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3f,11);
	return tms_sext(ret, 6);
}

static uint32_t rfield_s_07(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7f,10);
	return tms_sext(ret, 7);
}

static uint32_t rfield_s_08(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_8();
	return (int32_t)(int8_t)ret;
}

static uint32_t rfield_s_09(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1ff,8);
	return tms_sext(ret, 9);
}

static uint32_t rfield_s_10(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3ff,7);
	return tms_sext(ret, 10);
}

static uint32_t rfield_s_11(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7ff,6);
	return tms_sext(ret, 11);
}

static uint32_t rfield_s_12(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0xfff,5);
	return tms_sext(ret, 12);
}

static uint32_t rfield_s_13(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1fff,4);
	return tms_sext(ret, 13);
}

static uint32_t rfield_s_14(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x3fff,3);
	return tms_sext(ret, 14);
}

static uint32_t rfield_s_15(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x7fff,2);
	return tms_sext(ret, 15);
}

static uint32_t rfield_s_16(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	if (offset & 0x0f)
	{
		RFIELDMAC(0xffff,1);
	}

	else
	{
		ret = TMS34010_RDMEM_WORD(offset);
	}

	return (int32_t)(int16_t)ret;
}

static uint32_t rfield_s_17(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC(0x1ffff,0);
	return tms_sext(ret, 17);
}

static uint32_t rfield_s_18(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3ffff,15);
	return tms_sext(ret, 18);
}

static uint32_t rfield_s_19(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7ffff,14);
	return tms_sext(ret, 19);
}

static uint32_t rfield_s_20(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xfffff,13);
	return tms_sext(ret, 20);
}

static uint32_t rfield_s_21(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1fffff,12);
	return tms_sext(ret, 21);
}

static uint32_t rfield_s_22(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3fffff,11);
	return tms_sext(ret, 22);
}

static uint32_t rfield_s_23(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7fffff,10);
	return tms_sext(ret, 23);
}

static uint32_t rfield_s_24(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xffffff,9);
	return tms_sext(ret, 24);
}

static uint32_t rfield_s_25(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1ffffff,8);
	return tms_sext(ret, 25);
}

static uint32_t rfield_s_26(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3ffffff,7);
	return tms_sext(ret, 26);
}

static uint32_t rfield_s_27(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7ffffff,6);
	return tms_sext(ret, 27);
}

static uint32_t rfield_s_28(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0xfffffff,5);
	return tms_sext(ret, 28);
}

static uint32_t rfield_s_29(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x1fffffff,4);
	return tms_sext(ret, 29);
}

static uint32_t rfield_s_30(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x3fffffff,3);
	return tms_sext(ret, 30);
}

static uint32_t rfield_s_31(tms34010_t *cpu, uint32_t offset)
{
	uint32_t ret;
	RFIELDMAC_BIG(0x7fffffff,2);
	return tms_sext(ret, 31);
}

static const tms34010_rfield_fn s_rfield_functions[64] =
{
	rfield_32  , rfield_z_01, rfield_z_02, rfield_z_03, rfield_z_04, rfield_z_05,
	rfield_z_06, rfield_z_07, rfield_z_08, rfield_z_09, rfield_z_10, rfield_z_11,
	rfield_z_12, rfield_z_13, rfield_z_14, rfield_z_15, rfield_z_16, rfield_z_17,
	rfield_z_18, rfield_z_19, rfield_z_20, rfield_z_21, rfield_z_22, rfield_z_23,
	rfield_z_24, rfield_z_25, rfield_z_26, rfield_z_27, rfield_z_28, rfield_z_29,
	rfield_z_30, rfield_z_31,
	rfield_32  , rfield_s_01, rfield_s_02, rfield_s_03, rfield_s_04, rfield_s_05,
	rfield_s_06, rfield_s_07, rfield_s_08, rfield_s_09, rfield_s_10, rfield_s_11,
	rfield_s_12, rfield_s_13, rfield_s_14, rfield_s_15, rfield_s_16, rfield_s_17,
	rfield_s_18, rfield_s_19, rfield_s_20, rfield_s_21, rfield_s_22, rfield_s_23,
	rfield_s_24, rfield_s_25, rfield_s_26, rfield_s_27, rfield_s_28, rfield_s_29,
	rfield_s_30, rfield_s_31
};
