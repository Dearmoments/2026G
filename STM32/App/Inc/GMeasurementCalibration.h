#ifndef __G_MEASUREMENT_CALIBRATION_H
#define __G_MEASUREMENT_CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "GMeasurement.h"

typedef enum
{
    G_MEASUREMENT_CALIBRATION_PROFILE_A = 0,
    G_MEASUREMENT_CALIBRATION_PROFILE_B
} GMeasurementCalibrationProfile;

/*
 * 选择并返回当前整机的幅频标定表。开机默认使用已完成实测的A表，
 * 选择结果只保存在RAM中，不写入Flash。
 *
 * A表基础系数来自2026-07-29 High-Z信号源、50/100/200/250 mVpp整机
 * 实测，固定应用0.5换算，对应当前50 ohm信号源参数设置值。
 * B表来自2026-08-01第二台信号源整机实测，共30个频点，覆盖10 kHz～
 * 500 kHz；未列出的频率由相邻标定点线性插值。
 * 更改模拟前端、增益、终端方式或ADC/FPGA缩放后必须重新标定。
 */
uint8_t GMeasurementCalibration_Select(
    GMeasurementCalibrationProfile profile);
GMeasurementCalibrationProfile
GMeasurementCalibration_GetActiveProfile(void);
const GMeasurementCalibration *GMeasurementCalibration_Get(void);

#ifdef __cplusplus
}
#endif

#endif /* __G_MEASUREMENT_CALIBRATION_H */
