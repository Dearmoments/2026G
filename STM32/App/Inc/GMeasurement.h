#ifndef __G_MEASUREMENT_H
#define __G_MEASUREMENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "SpectrumAnalyzer.h"

#include <stdint.h>

#define G_MEASUREMENT_WAVEFORM_SAMPLE_RATE_HZ  5000000.0f
#define G_MEASUREMENT_WAVEFORM_POINTS          256U

typedef struct
{
    float frequency_hz;
    float mv_per_code;
} GMeasurementCalibrationPoint;

typedef struct
{
    const GMeasurementCalibrationPoint *points;
    uint8_t point_count;
} GMeasurementCalibration;

/*
 * 一次幅值查表的完整结果，供运行时诊断记录使用。
 * 当频率落在表外或表只有一个点时，left_index/right_index相同。
 */
typedef struct
{
    uint8_t left_index;
    uint8_t right_index;
    float ratio;
    float mv_per_code;
} GMeasurementCalibrationLookup;

typedef struct
{
    uint8_t harmonic;
    float frequency_hz;
    float amplitude_mv;
    float phase_rad;
} GMeasurementComponent;

typedef struct
{
    uint8_t valid;
    uint8_t component_count;
    uint8_t spur_valid;
    float fundamental_hz;
    float upp_mv;
    float urms_mv;
    float spur_frequency_hz;
    float spur_amplitude_mv;
    GMeasurementComponent components[SPECTRUM_MAX_COMPONENTS];
} GMeasurementResult;

typedef struct
{
    uint8_t valid;
    uint8_t cycles;
    uint16_t point_count;
    float start_sample;
    float span_samples;
    int16_t minimum_code;
    int16_t maximum_code;
    int16_t points[G_MEASUREMENT_WAVEFORM_POINTS];
} GMeasurementWaveform;

/*
 * 把频谱分析得到的 ADC/FPGA 码值换算为输入端毫伏值。
 *
 * calibration 必须按 frequency_hz 严格递增排列。频点之间线性插值，
 * 频点范围以外使用最近端点。没有有效标定表时返回 0，不输出伪造毫伏值。
 */
uint8_t GMeasurement_Convert(const SpectrumResult *spectrum,
                             const GMeasurementCalibration *calibration,
                             GMeasurementResult *measurement);

/* 返回指定频率实际命中的标定点、插值比例和最终换算系数。 */
uint8_t GMeasurement_GetCalibrationLookup(
    const GMeasurementCalibration *calibration,
    float frequency_hz,
    GMeasurementCalibrationLookup *lookup);

/*
 * 从 5 MSPS 波形帧中按基波正向过零点对齐，生成固定 256 点的 1 周期
 * 或 3 周期屏幕无关波形数据。cycles 只接受 1 或 3。
 */
uint8_t GMeasurement_BuildWaveform(const int16_t *samples,
                                   uint16_t sample_count,
                                   float sample_rate_hz,
                                   float fundamental_hz,
                                   uint8_t cycles,
                                   GMeasurementWaveform *waveform);

#ifdef __cplusplus
}
#endif

#endif /* __G_MEASUREMENT_H */
