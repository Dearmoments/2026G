#ifndef __HMI_PANEL_H
#define __HMI_PANEL_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

#include <stdint.h>

/*
 * ds_final1.HMI的大屏动态控件：
 * t0/t1、t2/t3、t4/t5分别显示三组频率/幅值，
 * t6/t7/t8分别显示峰峰值、真有效值和基频。
 * s0的add/cle命令使用数字objid，不是字符串控件名。
 */
#ifndef HMI_PANEL_WAVEFORM_OBJ_ID
#define HMI_PANEL_WAVEFORM_OBJ_ID 1U
#endif

#define HMI_PANEL_SPECTRUM_COMPONENT_COUNT 3U
#define HMI_PANEL_MAX_COMPONENTS           HMI_PANEL_SPECTRUM_COMPONENT_COUNT
/* ds_final1.HMI中s0宽度为413像素，每帧严格发送413个add点。 */
#define HMI_PANEL_MAX_DRAW_POINTS          413U

typedef enum
{
    HMI_PANEL_BUTTON_NONE = 0,
    HMI_PANEL_BUTTON_SINGLE_PERIOD,
    HMI_PANEL_BUTTON_THREE_PERIODS,
    HMI_PANEL_BUTTON_SPECTRUM,
    HMI_PANEL_BUTTON_PARAMS,
    HMI_PANEL_BUTTON_CALIBRATION_A,
    HMI_PANEL_BUTTON_CALIBRATION_B
} HmiPanelButton;

typedef enum
{
    HMI_PANEL_VIEW_SINGLE_PERIOD = 0,
    HMI_PANEL_VIEW_THREE_PERIODS,
    HMI_PANEL_VIEW_SPECTRUM,
    HMI_PANEL_VIEW_PARAMS
} HmiPanelView;

/* 电压字段单位为0.01 mV，避免屏幕文本格式化依赖浮点printf。 */
typedef struct
{
    uint32_t vppCentiMv;
    uint32_t vrmsCentiMv;
    uint32_t fundamentalHz;
} HmiPanelSignalParams;

/* amplitudeCentiMv单位为0.01 mV；频谱高度只使用帧内相对比例。 */
typedef struct
{
    uint32_t frequencyHz;
    uint32_t amplitudeCentiMv;
} HmiPanelSpectrumComponent;

void HmiPanel_Init(UART_HandleTypeDef *uart);
void HmiPanel_ShowBoot(void);
void HmiPanel_ShowNoSignal(void);

void HmiPanel_RequestView(HmiPanelView view);
HmiPanelView HmiPanel_GetActiveView(void);
uint8_t HmiPanel_GetAndClearButton(HmiPanelButton *button);

void HmiPanel_UpdateMeasurement(
    const HmiPanelSignalParams *params,
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz);
void HmiPanel_UpdateTimeWaveformInt16(
    HmiPanelView view,
    const int16_t *samples,
    uint16_t count);
void HmiPanel_SetSignalParams(const HmiPanelSignalParams *params);
void HmiPanel_SetSpectrumComponents(
    const HmiPanelSpectrumComponent *components,
    uint8_t count);
void HmiPanel_DrawSpectrumComponents(
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz);
void HmiPanel_UpdateSpectrum(
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz);
void HmiPanel_DrawWaveformBytes(const uint8_t *points, uint16_t count);
void HmiPanel_DrawWaveformInt16(const int16_t *samples, uint16_t count);
void HmiPanel_DrawSpectrumBytes(const uint8_t *bins, uint16_t count);

/*
 * 绘图发送任务。每次调用最多发送4个add点，切页或新任务会取消旧任务。
 */
void HmiPanel_ProcessTx(void);

/* 由Core层唯一HAL UART回调分发器调用。 */
void HmiPanel_OnUartRxComplete(UART_HandleTypeDef *huart);
void HmiPanel_OnUartError(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* __HMI_PANEL_H */
