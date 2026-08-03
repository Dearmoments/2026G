#ifndef __G_SIGNAL_FLOW_H
#define __G_SIGNAL_FLOW_H

#ifdef __cplusplus
extern "C" {
#endif

#include "GMeasurementCalibration.h"

#include <stdint.h>

/* 临时标定排查日志；问题确认后可在编译选项中定义为0关闭。 */
#ifndef G_SIGNAL_FLOW_CALIBRATION_DIAGNOSTICS_ENABLE
#define G_SIGNAL_FLOW_CALIBRATION_DIAGNOSTICS_ENABLE 1U
#endif

/* 初始化 FPGA 采集、串口报告状态并启动第一帧分析采集。 */
void GSignalFlow_Init(void);

/*
 * 裸机主循环任务：
 * 1. 读取 1.25 MSPS 分析帧并完成 FFT、频率和参数计算。
 * 2. 读取 5 MSPS 波形帧并生成与屏幕分辨率无关的 1/3 周期绘图数据。
 * 3. 当前通过 USART1 输出，淘晶驰屏到货后复用同一结果结构。
 */
void GSignalFlow_Process(void);

/* 选择波形页显示 1 个或 3 个完整周期；成功返回 1。 */
uint8_t GSignalFlow_SetWaveformCycles(uint8_t cycles);

/* 选择电压标定表；若已有有效FFT结果则立即重算并发布测量值。 */
uint8_t GSignalFlow_SetCalibrationProfile(
    GMeasurementCalibrationProfile profile);

/* 供后续串口屏适配层读取，不暴露 FPGA、FFT 或标定内部状态。 */
const GMeasurementResult *GSignalFlow_GetLatestMeasurement(void);
const GMeasurementWaveform *GSignalFlow_GetLatestWaveform(void);
uint32_t GSignalFlow_GetMeasurementVersion(void);
uint32_t GSignalFlow_GetWaveformVersion(void);

#ifdef __cplusplus
}
#endif

#endif /* __G_SIGNAL_FLOW_H */
