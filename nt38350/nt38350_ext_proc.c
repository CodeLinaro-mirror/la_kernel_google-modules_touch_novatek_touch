/*
 * Copyright (C) 2020 Novatek, Inc.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 */


#include <linux/proc_fs.h>
#include <linux/seq_file.h>

#include "nt38350.h"

#if NVT_TOUCH_EXT_PROC
#define NVT_FW_VERSION "nvt_fw_version"
#define NVT_BASELINE "nvt_baseline"
#define NVT_RAW "nvt_raw"
#define NVT_DIFF "nvt_diff"
#define NVT_CHIP_ID "nvt_chip_id"

#define BUS_TRANSFER_LENGTH  64

#define XDATA_SECTOR_SIZE   256

static uint8_t xdata_tmp[2048] = {0};
static int32_t xdata[2048] = {0};
static uint8_t chip_id[8] = {0};

static struct proc_dir_entry *NVT_proc_fw_version_entry;
static struct proc_dir_entry *NVT_proc_baseline_entry;
static struct proc_dir_entry *NVT_proc_raw_entry;
static struct proc_dir_entry *NVT_proc_diff_entry;
static struct proc_dir_entry *NVT_proc_chip_id_entry;

/*******************************************************
Description:
	Novatek touchscreen get firmware pipe function.

return:
	Executive outcomes. 0---pipe 0. 1---pipe 1.
*******************************************************/
uint8_t nvt_get_fw_pipe(void)
{
	uint8_t buf[8]= {0};

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(I2C_FW_Address, ts->mmap->EVENT_BUF_ADDR | EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE);

	//---read fw status---
	buf[0] = EVENT_MAP_HANDSHAKING_or_SUB_CMD_BYTE;
	buf[1] = 0x00;
	CTP_I2C_READ(ts->client, I2C_FW_Address, buf, 2);

	//NVT_LOG("FW pipe=%d, buf[1]=0x%02X\n", (buf[1]&0x01), buf[1]);

	return (buf[1] & 0x01);
}

/*******************************************************
Description:
	Novatek touchscreen read meta data function.

return:
	n.a.
*******************************************************/
void nvt_read_mdata(uint32_t xdata_addr, uint32_t xdata_btn_addr)
{
	int32_t i = 0;
	uint8_t buf[BUS_TRANSFER_LENGTH + 1] = {0};
	int32_t data_len = 0;
	int32_t loop_cnt = 0;
	int32_t residual_len = 0;

	//---set read data length---
	data_len = ts->x_num * ts->y_num * 2;
	loop_cnt = data_len / BUS_TRANSFER_LENGTH;
	residual_len = data_len % BUS_TRANSFER_LENGTH;

	//printk("data_len=%d, loop_cnt=%d, residual_len=%d\n", data_len, loop_cnt, residual_len);

	//read xdata : step 1
	for (i = 0; i < loop_cnt; i++) {
		//---change xdata index---
		nvt_set_page(I2C_FW_Address, (xdata_addr + i * BUS_TRANSFER_LENGTH));
		//---read data---
		buf[0] = ((xdata_addr + i * BUS_TRANSFER_LENGTH) & 0xFF);
		CTP_I2C_READ(ts->client, I2C_FW_Address, buf, BUS_TRANSFER_LENGTH + 1);
		memcpy((xdata_tmp + i * BUS_TRANSFER_LENGTH), (buf + 1), BUS_TRANSFER_LENGTH);
		//printk("addr=0x%05X\n", (xdata_addr + i * BUS_TRANSFER_LENGTH));
	}

	//read residual xdata : step2
	if (residual_len != 0) {
		//---change xdata index---
		nvt_set_page(I2C_FW_Address, (xdata_addr + loop_cnt * BUS_TRANSFER_LENGTH));
		//---read data---
		buf[0] = ((xdata_addr + loop_cnt * BUS_TRANSFER_LENGTH) & 0xFF);
		CTP_I2C_READ(ts->client, I2C_FW_Address, buf, residual_len + 1);
		memcpy((xdata_tmp + loop_cnt * BUS_TRANSFER_LENGTH), (buf + 1), residual_len);
		//printk("addr=0x%05X\n", (xdata_addr + loop_cnt * BUS_TRANSFER_LENGTH));
	}

	//---2bytes-to-1data---
	for (i = 0; i < (data_len / 2); i++) {
		xdata[i] = (int16_t)(xdata_tmp[i * 2] + 256 * xdata_tmp[i * 2 + 1]);
	}

#if TOUCH_KEY_NUM > 0
	//read button xdata : step3
	//---change xdata index---
	nvt_set_page(I2C_FW_Address, xdata_btn_addr);

	//---read data---
	buf[0] = (xdata_btn_addr & 0xFF);
	CTP_I2C_READ(ts->client, I2C_FW_Address, buf, (TOUCH_KEY_NUM * 2 + 1));

	//---2bytes-to-1data---
	for (i = 0; i < TOUCH_KEY_NUM; i++) {
		xdata[ts->x_num * ts->y_num + i] = (int16_t)(buf[1 + i * 2] + 256 * buf[1 + i * 2 + 1]);
	}
#endif

	//---set xdata index to EVENT BUF ADDR---
	nvt_set_page(I2C_FW_Address, ts->mmap->EVENT_BUF_ADDR);
}

/*******************************************************
Description:
    Novatek touchscreen get meta data function.

return:
    n.a.
*******************************************************/
void nvt_get_mdata(int32_t *buf, uint8_t *m_x_num, uint8_t *m_y_num)
{
    *m_x_num = ts->x_num;
    *m_y_num = ts->y_num;
    memcpy(buf, xdata, ((ts->x_num * ts->y_num + TOUCH_KEY_NUM) * sizeof(int32_t)));
}

/*******************************************************
Description:
	Novatek touchscreen firmware version show function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_fw_version_show(struct seq_file *m, void *v)
{
	seq_printf(m, "fw_ver=%d, x_num=%d, y_num=%d, button_num=%d\n", ts->fw_ver, ts->x_num, ts->y_num, ts->max_button_num);
	return 0;
}


/*******************************************************
Description:
	Novatek touchscreen chip id show function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_chip_id_show(struct seq_file *m, void *v)
{
	seq_printf(m, "chip_id=[0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X]\n", chip_id[1], chip_id[2], chip_id[3], chip_id[4], chip_id[5], chip_id[6]);
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print show
	function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t c_show(struct seq_file *m, void *v)
{
	int32_t i = 0;
	int32_t j = 0;

	for (i = 0; i < ts->y_num; i++) {
		for (j = 0; j < ts->x_num; j++) {
			seq_printf(m, "%5d, ", xdata[i * ts->x_num + j]);
		}
		seq_puts(m, "\n");
	}

#if TOUCH_KEY_NUM > 0
	for (i = 0; i < TOUCH_KEY_NUM; i++) {
		seq_printf(m, "%5d, ", xdata[ts->x_num * ts->y_num + i]);
	}
	seq_puts(m, "\n");
#endif

	seq_printf(m, "\n\n");
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print start
	function.

return:
	Executive outcomes. 1---call next function.
	NULL---not call next function and sequence loop
	stop.
*******************************************************/
static void *c_start(struct seq_file *m, loff_t *pos)
{
	return *pos < 1 ? (void *)1 : NULL;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print next
	function.

return:
	Executive outcomes. NULL---no next and call sequence
	stop function.
*******************************************************/
static void *c_next(struct seq_file *m, void *v, loff_t *pos)
{
	++*pos;
	return NULL;
}

/*******************************************************
Description:
	Novatek touchscreen xdata sequence print stop
	function.

return:
	n.a.
*******************************************************/
static void c_stop(struct seq_file *m, void *v)
{
	return;
}

const struct seq_operations nvt_fw_version_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_fw_version_show
};

const struct seq_operations nvt_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_show
};

const struct seq_operations nvt_chip_id_seq_ops = {
	.start  = c_start,
	.next   = c_next,
	.stop   = c_stop,
	.show   = c_chip_id_show
};

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_fw_version open
	function.

return:
	n.a.
*******************************************************/
static int32_t nvt_fw_version_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_fw_version_seq_ops);
}

static const struct file_operations nvt_fw_version_fops = {
	.owner = THIS_MODULE,
	.open = nvt_fw_version_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_chip_id open
	function.

return:
	n.a.
*******************************************************/
static int32_t nvt_chip_id_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_chip_id_info(chip_id)) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_chip_id_seq_ops);
}

static const struct file_operations nvt_chip_id_fops = {
	.owner = THIS_MODULE,
	.open = nvt_chip_id_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};
/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_baseline open function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t nvt_baseline_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_read_mdata(ts->mmap->BASELINE_ADDR, ts->mmap->BASELINE_BTN_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

static const struct file_operations nvt_baseline_fops = {
	.owner = THIS_MODULE,
	.open = nvt_baseline_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_raw open function.

return:
	Executive outcomes. 0---succeed.
*******************************************************/
static int32_t nvt_raw_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->RAW_PIPE0_ADDR, ts->mmap->RAW_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->RAW_PIPE1_ADDR, ts->mmap->RAW_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

static const struct file_operations nvt_raw_fops = {
	.owner = THIS_MODULE,
	.open = nvt_raw_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

/*******************************************************
Description:
	Novatek touchscreen /proc/nvt_diff open function.

return:
	Executive outcomes. 0---succeed. negative---failed.
*******************************************************/
static int32_t nvt_diff_open(struct inode *inode, struct file *file)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->DIFF_PIPE0_ADDR, ts->mmap->DIFF_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->DIFF_PIPE1_ADDR, ts->mmap->DIFF_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return seq_open(file, &nvt_seq_ops);
}

static const struct file_operations nvt_diff_fops = {
	.owner = THIS_MODULE,
	.open = nvt_diff_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = seq_release,
};

/*******************************************************
Description:
	Novatek touchscreen extra function proc. file node
	initial function.

return:
	Executive outcomes. 0---succeed. -12---failed.
*******************************************************/
int32_t nvt_extra_proc_init(void)
{
#if NVT_TOUCH_EXT_PROC_INIT
	NVT_proc_fw_version_entry = proc_create(NVT_FW_VERSION, 0444, NULL,&nvt_fw_version_fops);
	if (NVT_proc_fw_version_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_FW_VERSION);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_FW_VERSION);
	}

	NVT_proc_baseline_entry = proc_create(NVT_BASELINE, 0444, NULL,&nvt_baseline_fops);
	if (NVT_proc_baseline_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_BASELINE);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_BASELINE);
	}

	NVT_proc_raw_entry = proc_create(NVT_RAW, 0444, NULL,&nvt_raw_fops);
	if (NVT_proc_raw_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_RAW);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_RAW);
	}

	NVT_proc_diff_entry = proc_create(NVT_DIFF, 0444, NULL,&nvt_diff_fops);
	if (NVT_proc_diff_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_DIFF);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_DIFF);
	}

	NVT_proc_chip_id_entry = proc_create(NVT_CHIP_ID, 0444, NULL,&nvt_chip_id_fops);
	if (NVT_proc_chip_id_entry == NULL) {
		NVT_ERR("create proc/%s Failed!\n", NVT_CHIP_ID);
		return -ENOMEM;
	} else {
		NVT_LOG("create proc/%s Succeeded!\n", NVT_CHIP_ID);
	}
#else
	NVT_LOG("nvt proc not init\n");
#endif
	return 0;
}

/*******************************************************
Description:
	Novatek touchscreen extra function proc. file node
	deinitial function.

return:
	n.a.
*******************************************************/
void nvt_extra_proc_deinit(void)
{
	if (NVT_proc_fw_version_entry != NULL) {
		remove_proc_entry(NVT_FW_VERSION, NULL);
		NVT_proc_fw_version_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_FW_VERSION);
	}

	if (NVT_proc_baseline_entry != NULL) {
		remove_proc_entry(NVT_BASELINE, NULL);
		NVT_proc_baseline_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_BASELINE);
	}

	if (NVT_proc_raw_entry != NULL) {
		remove_proc_entry(NVT_RAW, NULL);
		NVT_proc_raw_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_RAW);
	}

	if (NVT_proc_diff_entry != NULL) {
		remove_proc_entry(NVT_DIFF, NULL);
		NVT_proc_diff_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_DIFF);
	}

	if (NVT_proc_chip_id_entry != NULL) {
		remove_proc_entry(NVT_CHIP_ID, NULL);
		NVT_proc_chip_id_entry = NULL;
		NVT_LOG("Removed /proc/%s\n", NVT_CHIP_ID);
	}
}

/* sysfs */
#if NVT_TOUCH_EXT_SYSFS
static ssize_t nvt_fw_version_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return sprintf(buf, "fw_ver=%d, x_num=%d, y_num=%d, button_num=%d\n",
			ts->fw_ver, ts->x_num, ts->y_num, ts->max_button_num);
}

static ssize_t nvt_baseline_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	int32_t x = 0;
	int32_t y = 0;
	int32_t iArrayIndex = 0;
	int32_t ret = 0;

	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_read_mdata(ts->mmap->BASELINE_ADDR, ts->mmap->BASELINE_BTN_ADDR);

	nvt_change_mode(NORMAL_MODE);

	for (y = 0; y < ts->y_num; y++) {
		for (x = 0; x < ts->x_num; x++) {
			iArrayIndex = y * ts->x_num + x;
			ret += sprintf(buf + iArrayIndex * 7 + y * 2, "%5d, ", xdata[iArrayIndex]);
		}
		ret += sprintf(buf + (iArrayIndex + 1) * 7 + y * 2,"\r\n");
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return ret;
}

static ssize_t nvt_raw_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	int32_t x = 0;
	int32_t y = 0;
	int32_t iArrayIndex = 0;
	int32_t ret = 0;

	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->RAW_PIPE0_ADDR, ts->mmap->RAW_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->RAW_PIPE1_ADDR, ts->mmap->RAW_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	for (y = 0; y < ts->y_num; y++) {
		for (x = 0; x < ts->x_num; x++) {
			iArrayIndex = y * ts->x_num + x;
			ret += sprintf(buf + iArrayIndex * 7 + y * 2, "%5d, ", xdata[iArrayIndex]);
		}
		ret += sprintf(buf + (iArrayIndex + 1) * 7 + y * 2,"\r\n");
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return ret;
}

static ssize_t nvt_diff_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	int32_t x = 0;
	int32_t y = 0;
	int32_t iArrayIndex = 0;
	int32_t ret = 0;

	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_clear_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	nvt_change_mode(TEST_MODE_2);

	if (nvt_check_fw_status()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_info()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	if (nvt_get_fw_pipe() == 0)
		nvt_read_mdata(ts->mmap->DIFF_PIPE0_ADDR, ts->mmap->DIFF_BTN_PIPE0_ADDR);
	else
		nvt_read_mdata(ts->mmap->DIFF_PIPE1_ADDR, ts->mmap->DIFF_BTN_PIPE1_ADDR);

	nvt_change_mode(NORMAL_MODE);

	for (y = 0; y < ts->y_num; y++) {
		for (x = 0; x < ts->x_num; x++) {
			iArrayIndex = y * ts->x_num + x;
			ret += sprintf(buf + iArrayIndex * 7 + y * 2, "%5d, ", xdata[iArrayIndex]);
		}
		ret += sprintf(buf + (iArrayIndex + 1) * 7 + y * 2,"\r\n");
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return ret;
}

static ssize_t nvt_chip_id_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{

	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
        nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_chip_id_info(chip_id)) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");
	return sprintf(buf, "chip_id=[0x%02X 0x%02X 0x%02X 0x%02X 0x%02X 0x%02X]\n", chip_id[1], chip_id[2], chip_id[3], chip_id[4], chip_id[5], chip_id[6]);





	return 0;
}

static ssize_t nvt_chip_power_down(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
    nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_ts_enter_power_down()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return 0;
}

static ssize_t nvt_chip_power_up(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	NVT_LOG("nvt_chip_power_up\n");
	nvt_bootloader_reset();
	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return 0;
}

static ssize_t nvt_chip_sleep(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	if (nvt_ts_enter_sleep()) {
		mutex_unlock(&ts->lock);
		return -EAGAIN;
	}

	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return 0;
}

static ssize_t nvt_chip_wakeup(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	if (mutex_lock_interruptible(&ts->lock)) {
		return -ERESTARTSYS;
	}

	NVT_LOG("++\n");

#if NVT_TOUCH_ESD_PROTECT
	nvt_esd_check_enable(false);
#endif /* #if NVT_TOUCH_ESD_PROTECT */

	NVT_LOG("nvt_chip_wakeup\n");
	nvt_bootloader_reset();
	mutex_unlock(&ts->lock);

	NVT_LOG("--\n");

	return 0;
}

static DEVICE_ATTR(nvt_fw_version, S_IRUGO, nvt_fw_version_show, NULL);
static DEVICE_ATTR(nvt_baseline, S_IRUGO, nvt_baseline_show, NULL);
static DEVICE_ATTR(nvt_raw, S_IRUGO, nvt_raw_show, NULL);
static DEVICE_ATTR(nvt_diff, S_IRUGO, nvt_diff_show, NULL);
static DEVICE_ATTR(nvt_chip_id, S_IRUGO, nvt_chip_id_show, NULL);
static DEVICE_ATTR(nvt_chip_power_down, S_IRUGO, nvt_chip_power_down, NULL);
static DEVICE_ATTR(nvt_chip_power_up, S_IRUGO, nvt_chip_power_up, NULL);
static DEVICE_ATTR(nvt_chip_sleep, S_IRUGO, nvt_chip_sleep, NULL);
static DEVICE_ATTR(nvt_chip_wakeup, S_IRUGO, nvt_chip_wakeup, NULL);

static struct attribute *nvt_ts_attributes[] = {
	&dev_attr_nvt_fw_version.attr,
	&dev_attr_nvt_baseline.attr,
	&dev_attr_nvt_raw.attr,
	&dev_attr_nvt_diff.attr,
	&dev_attr_nvt_chip_id.attr,
	&dev_attr_nvt_chip_power_down.attr,
	&dev_attr_nvt_chip_power_up.attr,
	&dev_attr_nvt_chip_sleep.attr,
	&dev_attr_nvt_chip_wakeup.attr,
	NULL
};

static struct attribute_group nvt_ts_attribute_group = {
	.attrs = nvt_ts_attributes,
};

#define NVT_TOUCH_SYSFS_LINK "nvt_touch"
int32_t nvt_touch_sysfs_init(void)
{
	int32_t ret = 0;

	NVT_LOG("nvt create sysfs init\n");
	ret = sysfs_create_link(ts->input_dev->dev.kobj.parent, &ts->input_dev->dev.kobj, NVT_TOUCH_SYSFS_LINK);
	if (ret != 0) {
		NVT_ERR("nvt sysfs create link %s failed. ret=%d", NVT_TOUCH_SYSFS_LINK, ret);
		goto exit_nvt_touch_sysfs_init;
	}

	ret = sysfs_create_group(&ts->input_dev->dev.kobj, &nvt_ts_attribute_group);
	if (ret != 0) {
		NVT_ERR("nvt sysfs create group failed. ret=%d\n", ret);
		goto exit_nvt_touch_sysfs_init;
	}

exit_nvt_touch_sysfs_init:
	return ret;
}

void nvt_touch_sysfs_deinit(void)
{
	NVT_LOG("nvt sysfs deinit\n");
	sysfs_remove_group(&ts->input_dev->dev.kobj, &nvt_ts_attribute_group);

	sysfs_remove_link(ts->input_dev->dev.kobj.parent, NVT_TOUCH_SYSFS_LINK);
}
#endif
#endif
