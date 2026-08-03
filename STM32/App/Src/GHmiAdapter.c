#include "GHmiAdapter.h"

#include "GFrequencyDisplay.h"
#include "GSignalFlow.h"
#include "HmiPanel.h"
#include "stm32f4xx_hal.h"

#include <stddef.h>

#define G_HMI_TEXT_REFRESH_MS 250U

static uint32_t s_MeasurementVersion;
static uint32_t s_WaveformVersion;
static GFrequencyDisplayFilter s_FrequencyFilter;
static HmiPanelSignalParams s_Params;
static HmiPanelSpectrumComponent
    s_Components[HMI_PANEL_MAX_COMPONENTS];
static uint8_t s_ComponentCount;
static uint8_t s_MeasurementValid;
static uint8_t s_ParamsPending;
static uint8_t s_ComponentsPending;
static uint8_t s_SpectrumPending;
static uint8_t s_WaveformPending;
static uint8_t s_WaveformSnapshotPending;
static uint8_t s_SpectrumSnapshotPending;
static uint8_t s_NoSignalActive;
static uint32_t s_LastParamTick;

static uint32_t GHmiAdapter_RoundPositive(float value)
{
    if (value <= 0.0f)
    {
        return 0UL;
    }
    if (value >= 4294967040.0f)
    {
        return 0xFFFFFFFFUL;
    }
    return (uint32_t)(value + 0.5f);
}

static uint32_t GHmiAdapter_MillivoltsToCenti(float millivolts)
{
    /*
     * GMeasurementResult以float毫伏发布。这里先转为百分之一毫伏定点数，
     * 避免在HmiPanel中启用浮点printf，同时保留两位真实小数。
     */
    if (millivolts <= 0.0f)
    {
        return 0UL;
    }
    if (millivolts >= 42949600.0f)
    {
        return 0xFFFFFFFFUL;
    }
    return (uint32_t)(millivolts * 100.0f + 0.5f);
}

static void GHmiAdapter_CacheMeasurement(
    const GMeasurementResult *measurement)
{
    uint32_t display_fundamental_hz;
    uint8_t index;

    display_fundamental_hz =
        GFrequencyDisplay_Update(
            &s_FrequencyFilter,
            measurement->fundamental_hz);
    s_Params.vppCentiMv =
        GHmiAdapter_MillivoltsToCenti(measurement->upp_mv);
    s_Params.vrmsCentiMv =
        GHmiAdapter_MillivoltsToCenti(measurement->urms_mv);
    s_Params.fundamentalHz = display_fundamental_hz;

    s_ComponentCount = measurement->component_count;
    if (s_ComponentCount > HMI_PANEL_MAX_COMPONENTS)
    {
        s_ComponentCount = HMI_PANEL_MAX_COMPONENTS;
    }

    for (index = 0U;
         index < s_ComponentCount;
         index++)
    {
        uint8_t harmonic =
            measurement->components[index].harmonic;

        s_Components[index].frequencyHz =
            (harmonic != 0U) ?
                GFrequencyDisplay_GetHarmonic(
                    display_fundamental_hz,
                    harmonic) :
                GFrequencyDisplay_Quantize(
                    GHmiAdapter_RoundPositive(
                        measurement->components[index].frequency_hz));
        s_Components[index].amplitudeCentiMv =
            GHmiAdapter_MillivoltsToCenti(
                measurement->components[index].amplitude_mv);
    }
    for (; index < HMI_PANEL_MAX_COMPONENTS; index++)
    {
        s_Components[index].frequencyHz = 0UL;
        s_Components[index].amplitudeCentiMv = 0UL;
    }

    s_MeasurementValid = 1U;
    s_ParamsPending = 1U;
    s_ComponentsPending = 1U;
    s_SpectrumPending = 1U;
    s_NoSignalActive = 0U;
}

static void GHmiAdapter_PublishInactiveCaches(void)
{
    HmiPanelView view = HmiPanel_GetActiveView();

    if ((s_MeasurementValid != 0U) &&
        (view != HMI_PANEL_VIEW_PARAMS) &&
        (s_ParamsPending != 0U))
    {
        HmiPanel_SetSignalParams(&s_Params);
        s_ParamsPending = 0U;
    }

    if ((s_MeasurementValid != 0U) &&
        (view != HMI_PANEL_VIEW_SPECTRUM) &&
        ((s_ComponentsPending != 0U) ||
         (s_SpectrumPending != 0U)))
    {
        HmiPanel_UpdateSpectrum(
            s_Components,
            s_ComponentCount,
            0UL);
        s_ComponentsPending = 0U;
        s_SpectrumPending = 0U;
    }
}

static void GHmiAdapter_PublishWaveform(void)
{
    const GMeasurementWaveform *waveform;
    HmiPanelView expected_view;

    if (s_WaveformPending == 0U)
    {
        return;
    }

    waveform = GSignalFlow_GetLatestWaveform();
    if ((waveform == NULL) || (waveform->valid == 0U))
    {
        return;
    }

    expected_view = (waveform->cycles == 3U) ?
        HMI_PANEL_VIEW_THREE_PERIODS :
        HMI_PANEL_VIEW_SINGLE_PERIOD;

    if (HmiPanel_GetActiveView() != expected_view)
    {
        HmiPanel_UpdateTimeWaveformInt16(
            expected_view,
            waveform->points,
            waveform->point_count);
        s_WaveformPending = 0U;
        return;
    }

    /*
     * 时域页使用静态快照：后台继续采集并更新版本，但只有按下b0/b1、
     * 重新进入时域页或无信号恢复后才把一帧发布到当前活动视图。
     */
    if (s_WaveformSnapshotPending != 0U)
    {
        HmiPanel_UpdateTimeWaveformInt16(
            expected_view,
            waveform->points,
            waveform->point_count);
        s_WaveformSnapshotPending = 0U;
    }

    s_WaveformPending = 0U;
}

static void GHmiAdapter_RequestView(
    HmiPanelView view,
    uint32_t now)
{
    const GMeasurementWaveform *waveform;

    if (view == HMI_PANEL_VIEW_PARAMS)
    {
        if (s_MeasurementValid != 0U)
        {
            HmiPanel_SetSignalParams(&s_Params);
            s_ParamsPending = 0U;
        }
        HmiPanel_RequestView(view);
        s_LastParamTick = now;
        return;
    }

    if (view == HMI_PANEL_VIEW_SPECTRUM)
    {
        /*
         * 频谱页与时域页一样使用显式快照。先切换并取消旧绘图任务，
         * 再由本轮ProcessMeasurement从最新适配层缓存一次性发布图文。
         */
        s_SpectrumSnapshotPending = 1U;
        HmiPanel_RequestView(view);
        return;
    }

    s_WaveformSnapshotPending = 1U;
    waveform = GSignalFlow_GetLatestWaveform();
    if ((waveform != NULL) &&
        (waveform->valid != 0U) &&
        (((view == HMI_PANEL_VIEW_SINGLE_PERIOD) &&
          (waveform->cycles == 1U)) ||
         ((view == HMI_PANEL_VIEW_THREE_PERIODS) &&
          (waveform->cycles == 3U))))
    {
        HmiPanel_UpdateTimeWaveformInt16(
            view,
            waveform->points,
            waveform->point_count);
        s_WaveformPending = 0U;
        s_WaveformSnapshotPending = 0U;
    }
    HmiPanel_RequestView(view);
}

static void GHmiAdapter_HandleButton(uint32_t now)
{
    HmiPanelButton button = HMI_PANEL_BUTTON_NONE;

    if (HmiPanel_GetAndClearButton(&button) == 0U)
    {
        return;
    }

    switch (button)
    {
        case HMI_PANEL_BUTTON_SINGLE_PERIOD:
            (void)GSignalFlow_SetWaveformCycles(1U);
            GHmiAdapter_RequestView(
                HMI_PANEL_VIEW_SINGLE_PERIOD,
                now);
            break;

        case HMI_PANEL_BUTTON_THREE_PERIODS:
            (void)GSignalFlow_SetWaveformCycles(3U);
            GHmiAdapter_RequestView(
                HMI_PANEL_VIEW_THREE_PERIODS,
                now);
            break;

        case HMI_PANEL_BUTTON_SPECTRUM:
            GHmiAdapter_RequestView(
                HMI_PANEL_VIEW_SPECTRUM,
                now);
            break;

        case HMI_PANEL_BUTTON_PARAMS:
            GHmiAdapter_RequestView(
                HMI_PANEL_VIEW_PARAMS,
                now);
            break;

        case HMI_PANEL_BUTTON_CALIBRATION_A:
            (void)GSignalFlow_SetCalibrationProfile(
                G_MEASUREMENT_CALIBRATION_PROFILE_A);
            break;

        case HMI_PANEL_BUTTON_CALIBRATION_B:
            (void)GSignalFlow_SetCalibrationProfile(
                G_MEASUREMENT_CALIBRATION_PROFILE_B);
            break;

        default:
            break;
    }
}

static void GHmiAdapter_ProcessMeasurement(
    uint32_t now)
{
    const GMeasurementResult *measurement;
    uint32_t version =
        GSignalFlow_GetMeasurementVersion();

    if (version != s_MeasurementVersion)
    {
        s_MeasurementVersion = version;
        measurement = GSignalFlow_GetLatestMeasurement();
        if ((measurement == NULL) ||
            (measurement->valid == 0U))
        {
            s_MeasurementValid = 0U;
            GFrequencyDisplay_Reset(&s_FrequencyFilter);
            s_ParamsPending = 0U;
            s_ComponentsPending = 0U;
            s_SpectrumPending = 0U;
            s_WaveformPending = 0U;
            s_WaveformSnapshotPending = 1U;
            s_SpectrumSnapshotPending = 1U;
            if (s_NoSignalActive == 0U)
            {
                HmiPanel_ShowNoSignal();
                s_NoSignalActive = 1U;
            }
            return;
        }
        GHmiAdapter_CacheMeasurement(measurement);
    }

    GHmiAdapter_PublishInactiveCaches();

    if ((s_MeasurementValid != 0U) &&
        (HmiPanel_GetActiveView() == HMI_PANEL_VIEW_PARAMS) &&
        (s_ParamsPending != 0U) &&
        ((uint32_t)(now - s_LastParamTick) >=
         G_HMI_TEXT_REFRESH_MS))
    {
        HmiPanel_SetSignalParams(&s_Params);
        s_ParamsPending = 0U;
        s_LastParamTick = now;
    }

    if ((s_MeasurementValid != 0U) &&
        (HmiPanel_GetActiveView() == HMI_PANEL_VIEW_SPECTRUM) &&
        (s_SpectrumSnapshotPending != 0U))
    {
        HmiPanel_UpdateSpectrum(
            s_Components,
            s_ComponentCount,
            0UL);
        s_ComponentsPending = 0U;
        s_SpectrumPending = 0U;
        s_SpectrumSnapshotPending = 0U;
    }
}

static void GHmiAdapter_ProcessWaveform(void)
{
    const GMeasurementWaveform *waveform;
    uint32_t version = GSignalFlow_GetWaveformVersion();

    if (version != s_WaveformVersion)
    {
        s_WaveformVersion = version;
        waveform = GSignalFlow_GetLatestWaveform();
        if ((waveform == NULL) || (waveform->valid == 0U))
        {
            s_WaveformPending = 0U;
            s_WaveformSnapshotPending = 1U;
            if (s_NoSignalActive == 0U)
            {
                HmiPanel_ShowNoSignal();
                s_NoSignalActive = 1U;
            }
            return;
        }
        s_WaveformPending = 1U;
        s_NoSignalActive = 0U;
    }

    GHmiAdapter_PublishWaveform();
}

void GHmiAdapter_Init(void)
{
    uint32_t now = HAL_GetTick();

    s_MeasurementVersion =
        GSignalFlow_GetMeasurementVersion();
    s_WaveformVersion =
        GSignalFlow_GetWaveformVersion();
    GFrequencyDisplay_Init(&s_FrequencyFilter);
    s_ComponentCount = 0U;
    s_MeasurementValid = 0U;
    s_ParamsPending = 0U;
    s_ComponentsPending = 0U;
    s_SpectrumPending = 0U;
    s_WaveformPending = 0U;
    s_WaveformSnapshotPending = 1U;
    s_SpectrumSnapshotPending = 1U;
    s_NoSignalActive = 1U;
    s_LastParamTick = now - G_HMI_TEXT_REFRESH_MS;
}

void GHmiAdapter_Process(void)
{
    uint32_t now = HAL_GetTick();

    GHmiAdapter_HandleButton(now);
    GHmiAdapter_ProcessMeasurement(now);
    GHmiAdapter_ProcessWaveform();
}
