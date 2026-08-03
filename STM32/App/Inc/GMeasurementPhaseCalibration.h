#ifndef __G_MEASUREMENT_PHASE_CALIBRATION_H
#define __G_MEASUREMENT_PHASE_CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#ifndef G_MEASUREMENT_PHASE_COMPENSATION_ENABLE
#define G_MEASUREMENT_PHASE_COMPENSATION_ENABLE 1U
#endif

/*
 * 返回FPGA 5 MSPS、3个Q2.16 SOS低通在指定频率处的展开相位。
 * 频率超出模型范围或输出指针无效时返回0。
 */
uint8_t GMeasurementPhaseCalibration_GetPhaseRad(float frequency_hz,
                                                 float *phase_rad);

#ifdef __cplusplus
}
#endif

#endif /* __G_MEASUREMENT_PHASE_CALIBRATION_H */
