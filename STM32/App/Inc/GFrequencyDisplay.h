#ifndef __G_FREQUENCY_DISPLAY_H
#define __G_FREQUENCY_DISPLAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define G_FREQUENCY_DISPLAY_HISTORY_SIZE  5U
#define G_FREQUENCY_DISPLAY_RESOLUTION_HZ 500UL

typedef struct
{
    uint32_t history_hz[G_FREQUENCY_DISPLAY_HISTORY_SIZE];
    uint8_t count;
    uint8_t next_index;
} GFrequencyDisplayFilter;

/*
 * 只处理串口屏显示值，不改变FFT原始频率、采样率或波形周期计算。
 * 第1、2个有效结果立即输出；累计3个结果后使用滚动中值，再按500 Hz量化。
 */
void GFrequencyDisplay_Init(GFrequencyDisplayFilter *filter);
void GFrequencyDisplay_Reset(GFrequencyDisplayFilter *filter);
uint32_t GFrequencyDisplay_Update(
    GFrequencyDisplayFilter *filter,
    float raw_frequency_hz);

uint32_t GFrequencyDisplay_Quantize(uint32_t frequency_hz);
uint32_t GFrequencyDisplay_GetHarmonic(
    uint32_t fundamental_hz,
    uint8_t harmonic);

#ifdef __cplusplus
}
#endif

#endif /* __G_FREQUENCY_DISPLAY_H */
