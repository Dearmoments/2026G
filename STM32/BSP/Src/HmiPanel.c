#include "HmiPanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define HMI_RX_FRAME_LEN        8U
#define HMI_TX_TIMEOUT_MS       20U
#define HMI_WAVEFORM_CHANNEL    0U
#define HMI_WAVEFORM_VALUE_MIN  20U
#define HMI_WAVEFORM_VALUE_MAX  235U
#define HMI_SPECTRUM_X_MARGIN_POINTS 12U
#define HMI_SPECTRUM_MIN_VISIBLE_AMP 48U
#define HMI_SPECTRUM_CURVE_BASELINE  0U
#define HMI_TX_POINTS_PER_CALL  4U

#define HMI_SPECTRUM_LABEL_X_MIN          365U
#define HMI_SPECTRUM_LABEL_X_MAX          778U
#define HMI_SPECTRUM_LABEL_Y             430U
#define HMI_SPECTRUM_LABEL_CLEAR_Y       422U
#define HMI_SPECTRUM_LABEL_AREA_HEIGHT    58U
#define HMI_SPECTRUM_LABEL_HEIGHT         35U
#define HMI_SPECTRUM_LABEL_MIN_GAP        1U
#define HMI_SPECTRUM_LABEL_FONT_ID        1U
#define HMI_SPECTRUM_LABEL_POINT_COLOR    65535U
#define HMI_SPECTRUM_LABEL_BACK_COLOR     0U
#define HMI_SPECTRUM_LABEL_BACKGROUND_STA 3U
#define HMI_SPECTRUM_LABEL_CN_WIDTH       20U
#define HMI_SPECTRUM_LABEL_ASCII_WIDTH    10U
#define HMI_SPECTRUM_LABEL_PADDING        2U
#define HMI_SPECTRUM_LABEL_TEXT_SIZE      24U
#define HMI_SPECTRUM_HARMONIC_TOLERANCE  5U

/* GBK bytes used by the TJC font resource. */
#define HMI_LABEL_TEXT_COMPONENT       "\xB7\xD6\xC1\xBF"
#define HMI_LABEL_TEXT_BASE            "\xBB\xF9\xB2\xA8"
#define HMI_LABEL_TEXT_HARMONIC_SUFFIX "\xB4\xCE\xD0\xB3\xB2\xA8"

typedef struct
{
    uint16_t anchorX;
    uint16_t x;
    uint16_t y;
    uint16_t width;
    char text[HMI_SPECTRUM_LABEL_TEXT_SIZE];
} HmiPanelSpectrumLabel;

static UART_HandleTypeDef *s_Uart;
static uint8_t s_RxByte;
static uint8_t s_RxFrame[HMI_RX_FRAME_LEN];
static uint8_t s_RxIndex;
static volatile HmiPanelButton s_PendingButton;
static volatile uint8_t s_ButtonReady;
static uint32_t s_RxErrorCount;

static HmiPanelView s_ActiveView = HMI_PANEL_VIEW_SINGLE_PERIOD;
static HmiPanelSignalParams s_Params;
static uint8_t s_ParamsValid;
static HmiPanelSpectrumComponent
    s_Components[HMI_PANEL_MAX_COMPONENTS];
static uint8_t s_ComponentCount;
static uint32_t s_SpectrumMaxDisplayFreqHz;

static uint8_t s_SinglePeriodPoints[HMI_PANEL_MAX_DRAW_POINTS];
static uint16_t s_SinglePeriodPointCount;
static uint8_t s_SinglePeriodValid;
static uint8_t s_ThreePeriodPoints[HMI_PANEL_MAX_DRAW_POINTS];
static uint16_t s_ThreePeriodPointCount;
static uint8_t s_ThreePeriodValid;

static uint8_t s_DrawPoints[HMI_PANEL_MAX_DRAW_POINTS];
static uint16_t s_DrawPointCount;
static uint16_t s_DrawPointIndex;
static uint8_t s_DrawClearPending;
static uint8_t s_DrawAtomicRefresh;
static uint8_t s_DrawRefreshStopped;
static uint8_t s_WorkPoints[HMI_PANEL_MAX_DRAW_POINTS];

static HmiPanelSpectrumLabel
    s_PendingSpectrumLabels[HMI_PANEL_MAX_COMPONENTS];
static uint8_t s_PendingSpectrumLabelCount;
static uint8_t s_PendingSpectrumLabelIndex;
static uint8_t s_SpectrumLabelClearPending;
static uint8_t s_SpectrumLabelUpdatePending;
static HmiPanelSpectrumLabel
    s_DisplayedSpectrumLabels[HMI_PANEL_MAX_COMPONENTS];
static uint8_t s_DisplayedSpectrumLabelCount;
static uint8_t s_DisplayedSpectrumLabelsValid;

static void HmiPanel_StartReceive(void)
{
    if ((s_Uart != NULL) &&
        (HAL_UART_Receive_IT(s_Uart, &s_RxByte, 1U) != HAL_OK))
    {
        s_RxErrorCount++;
    }
}

static uint8_t HmiPanel_SendCommand(const char *command)
{
    static const uint8_t terminator[3] = {0xFFU, 0xFFU, 0xFFU};
    size_t length;

    if ((s_Uart == NULL) || (command == NULL))
    {
        return 0U;
    }

    length = strlen(command);
    if ((length == 0U) || (length > 0xFFFFU))
    {
        return 0U;
    }

    if (HAL_UART_Transmit(s_Uart,
                          (uint8_t *)command,
                          (uint16_t)length,
                          HMI_TX_TIMEOUT_MS) != HAL_OK)
    {
        return 0U;
    }

    return (HAL_UART_Transmit(s_Uart,
                              (uint8_t *)terminator,
                              (uint16_t)sizeof(terminator),
                              HMI_TX_TIMEOUT_MS) == HAL_OK) ? 1U : 0U;
}

static void HmiPanel_SetText(const char *object_name, const char *text)
{
    char command[96];
    int written;

    if ((object_name == NULL) || (text == NULL))
    {
        return;
    }

    written = snprintf(command,
                       sizeof(command),
                       "%s.txt=\"%s\"",
                       object_name,
                       text);
    if ((written > 0) && ((size_t)written < sizeof(command)))
    {
        (void)HmiPanel_SendCommand(command);
    }
}

static uint8_t HmiPanel_SpectrumLabelsEqual(
    const HmiPanelSpectrumLabel *left,
    const HmiPanelSpectrumLabel *right,
    uint8_t count)
{
    uint8_t index;

    for (index = 0U; index < count; index++)
    {
        if ((left[index].x != right[index].x) ||
            (left[index].y != right[index].y) ||
            (left[index].width != right[index].width) ||
            (strcmp(left[index].text, right[index].text) != 0))
        {
            return 0U;
        }
    }
    return 1U;
}

static void HmiPanel_ScheduleSpectrumLabels(
    const HmiPanelSpectrumLabel *labels,
    uint8_t count)
{
    if (count > HMI_PANEL_MAX_COMPONENTS)
    {
        count = HMI_PANEL_MAX_COMPONENTS;
    }
    if ((labels == NULL) && (count > 0U))
    {
        count = 0U;
    }

    memset(s_PendingSpectrumLabels,
           0,
           sizeof(s_PendingSpectrumLabels));
    if (count > 0U)
    {
        memcpy(s_PendingSpectrumLabels,
               labels,
               (size_t)count * sizeof(s_PendingSpectrumLabels[0]));
    }
    s_PendingSpectrumLabelCount = count;
    s_PendingSpectrumLabelIndex = 0U;

    if ((s_DisplayedSpectrumLabelsValid != 0U) &&
        (s_DisplayedSpectrumLabelCount == count) &&
        HmiPanel_SpectrumLabelsEqual(
            s_DisplayedSpectrumLabels,
            s_PendingSpectrumLabels,
            count))
    {
        s_SpectrumLabelClearPending = 0U;
        s_SpectrumLabelUpdatePending = 0U;
        return;
    }

    s_SpectrumLabelClearPending = 1U;
    s_SpectrumLabelUpdatePending = 1U;
}

static void HmiPanel_CommitSpectrumLabels(void)
{
    memset(s_DisplayedSpectrumLabels,
           0,
           sizeof(s_DisplayedSpectrumLabels));
    if (s_PendingSpectrumLabelCount > 0U)
    {
        memcpy(s_DisplayedSpectrumLabels,
               s_PendingSpectrumLabels,
               (size_t)s_PendingSpectrumLabelCount *
                   sizeof(s_DisplayedSpectrumLabels[0]));
    }
    s_DisplayedSpectrumLabelCount = s_PendingSpectrumLabelCount;
    s_DisplayedSpectrumLabelsValid = 1U;
    s_SpectrumLabelUpdatePending = 0U;
}

static uint8_t HmiPanel_GetHarmonicOrder(
    uint32_t fundamental_hz,
    uint32_t frequency_hz,
    uint32_t *order)
{
    uint64_t rounded_order;
    uint64_t expected_frequency;
    uint64_t difference;

    if ((order == NULL) ||
        (fundamental_hz == 0UL) ||
        (frequency_hz == 0UL))
    {
        return 0U;
    }

    rounded_order =
        ((uint64_t)frequency_hz +
         ((uint64_t)fundamental_hz / 2ULL)) /
        (uint64_t)fundamental_hz;
    if ((rounded_order == 0ULL) ||
        (rounded_order > 0xFFFFFFFFULL))
    {
        return 0U;
    }

    expected_frequency =
        rounded_order * (uint64_t)fundamental_hz;
    difference = ((uint64_t)frequency_hz > expected_frequency) ?
        ((uint64_t)frequency_hz - expected_frequency) :
        (expected_frequency - (uint64_t)frequency_hz);
    if ((difference * 100ULL) >
        ((uint64_t)fundamental_hz *
         (uint64_t)HMI_SPECTRUM_HARMONIC_TOLERANCE))
    {
        return 0U;
    }

    *order = (uint32_t)rounded_order;
    return 1U;
}

static uint8_t HmiPanel_CountDecimalDigits(uint32_t value)
{
    uint8_t digits = 1U;

    while (value >= 10UL)
    {
        value /= 10UL;
        digits++;
    }
    return digits;
}

static void HmiPanel_FormatSpectrumLabel(
    HmiPanelSpectrumLabel *label,
    uint32_t fundamental_hz,
    uint32_t frequency_hz)
{
    uint32_t order = 0UL;
    uint8_t harmonic_valid;
    uint16_t width;

    if (label == NULL)
    {
        return;
    }

    harmonic_valid = HmiPanel_GetHarmonicOrder(
        fundamental_hz,
        frequency_hz,
        &order);
    if (harmonic_valid == 0U)
    {
        (void)snprintf(label->text,
                       sizeof(label->text),
                       "%s",
                       HMI_LABEL_TEXT_COMPONENT);
        width = (uint16_t)(
            (2U * HMI_SPECTRUM_LABEL_CN_WIDTH) +
            (2U * HMI_SPECTRUM_LABEL_PADDING));
    }
    else if (order == 1UL)
    {
        (void)snprintf(label->text,
                       sizeof(label->text),
                       "%s",
                       HMI_LABEL_TEXT_BASE);
        width = (uint16_t)(
            (2U * HMI_SPECTRUM_LABEL_CN_WIDTH) +
            (2U * HMI_SPECTRUM_LABEL_PADDING));
    }
    else
    {
        (void)snprintf(label->text,
                       sizeof(label->text),
                       "%lu%s",
                       (unsigned long)order,
                       HMI_LABEL_TEXT_HARMONIC_SUFFIX);
        width = (uint16_t)(
            ((uint16_t)HmiPanel_CountDecimalDigits(order) *
             HMI_SPECTRUM_LABEL_ASCII_WIDTH) +
            (3U * HMI_SPECTRUM_LABEL_CN_WIDTH) +
            (2U * HMI_SPECTRUM_LABEL_PADDING));
    }

    if (width >
        (HMI_SPECTRUM_LABEL_X_MAX - HMI_SPECTRUM_LABEL_X_MIN))
    {
        width =
            HMI_SPECTRUM_LABEL_X_MAX - HMI_SPECTRUM_LABEL_X_MIN;
    }
    label->width = width;
}

static void HmiPanel_LayoutSpectrumLabels(
    HmiPanelSpectrumLabel *labels,
    uint8_t count)
{
    int32_t previous_right = -32768L;
    int32_t next_left = 32767L;
    uint8_t have_previous = 0U;
    uint8_t have_next = 0U;
    uint8_t index;

    for (index = 0U; index < count; index++)
    {
        int32_t desired_left =
            (int32_t)labels[index].anchorX -
            ((int32_t)labels[index].width / 2L);

        if (desired_left < (int32_t)HMI_SPECTRUM_LABEL_X_MIN)
        {
            desired_left = (int32_t)HMI_SPECTRUM_LABEL_X_MIN;
        }
        if ((desired_left + (int32_t)labels[index].width) >
            (int32_t)HMI_SPECTRUM_LABEL_X_MAX)
        {
            desired_left =
                (int32_t)HMI_SPECTRUM_LABEL_X_MAX -
                (int32_t)labels[index].width;
        }

        if ((have_previous != 0U) &&
            (desired_left <
             (previous_right +
              (int32_t)HMI_SPECTRUM_LABEL_MIN_GAP)))
        {
            desired_left = previous_right +
                           (int32_t)HMI_SPECTRUM_LABEL_MIN_GAP;
        }

        labels[index].x = (uint16_t)desired_left;
        labels[index].y = HMI_SPECTRUM_LABEL_Y;
        previous_right = desired_left +
                         (int32_t)labels[index].width;
        have_previous = 1U;
    }

    for (index = count; index > 0U; index--)
    {
        HmiPanelSpectrumLabel *label = &labels[index - 1U];
        int32_t maximum_left;

        maximum_left = (have_next != 0U) ?
            (next_left -
             (int32_t)HMI_SPECTRUM_LABEL_MIN_GAP -
             (int32_t)label->width) :
            ((int32_t)HMI_SPECTRUM_LABEL_X_MAX -
             (int32_t)label->width);
        if ((int32_t)label->x > maximum_left)
        {
            label->x = (uint16_t)maximum_left;
        }
        if (label->x < HMI_SPECTRUM_LABEL_X_MIN)
        {
            label->x = HMI_SPECTRUM_LABEL_X_MIN;
        }
        next_left = (int32_t)label->x;
        have_next = 1U;
    }
}

static uint8_t HmiPanel_SendSpectrumLabelClear(void)
{
    char command[48];
    int written;

    written = snprintf(
        command,
        sizeof(command),
        "fill %u,%u,%u,%u,%u",
        (unsigned int)HMI_SPECTRUM_LABEL_X_MIN,
        (unsigned int)HMI_SPECTRUM_LABEL_CLEAR_Y,
        (unsigned int)(HMI_SPECTRUM_LABEL_X_MAX -
                       HMI_SPECTRUM_LABEL_X_MIN),
        (unsigned int)HMI_SPECTRUM_LABEL_AREA_HEIGHT,
        (unsigned int)HMI_SPECTRUM_LABEL_BACK_COLOR);
    if ((written > 0) && ((size_t)written < sizeof(command)))
    {
        return HmiPanel_SendCommand(command);
    }
    return 0U;
}

static uint8_t HmiPanel_SendSpectrumLabel(
    const HmiPanelSpectrumLabel *label)
{
    char command[128];
    int written;

    if (label == NULL)
    {
        return 0U;
    }
    written = snprintf(
        command,
        sizeof(command),
        "xstr %u,%u,%u,%u,%u,%u,%u,1,1,%u,\"%s\"",
        (unsigned int)label->x,
        (unsigned int)HMI_SPECTRUM_LABEL_Y,
        (unsigned int)label->width,
        (unsigned int)HMI_SPECTRUM_LABEL_HEIGHT,
        (unsigned int)HMI_SPECTRUM_LABEL_FONT_ID,
        (unsigned int)HMI_SPECTRUM_LABEL_POINT_COLOR,
        (unsigned int)HMI_SPECTRUM_LABEL_BACK_COLOR,
        (unsigned int)HMI_SPECTRUM_LABEL_BACKGROUND_STA,
        label->text);
    if ((written > 0) && ((size_t)written < sizeof(command)))
    {
        return HmiPanel_SendCommand(command);
    }
    return 0U;
}

static uint8_t HmiPanel_SendClearWaveform(void)
{
    char command[24];
    int written;

    written = snprintf(command,
                       sizeof(command),
                       "cle %u,255",
                       (unsigned int)HMI_PANEL_WAVEFORM_OBJ_ID);
    if ((written > 0) && ((size_t)written < sizeof(command)))
    {
        return HmiPanel_SendCommand(command);
    }
    return 0U;
}

static uint8_t HmiPanel_ScalePoint(uint8_t value)
{
    uint16_t scaled = (uint16_t)HMI_WAVEFORM_VALUE_MIN;

    scaled += ((uint16_t)value *
               (uint16_t)(HMI_WAVEFORM_VALUE_MAX -
                          HMI_WAVEFORM_VALUE_MIN)) / 255U;
    return (uint8_t)scaled;
}

static uint8_t HmiPanel_MapSpectrumAmplitude(
    uint32_t amplitude_centi_mv,
    uint32_t minimum_centi_mv,
    uint32_t maximum_centi_mv)
{
    uint32_t mapped;

    if (amplitude_centi_mv == 0UL)
    {
        return 0U;
    }
    if (maximum_centi_mv <= minimum_centi_mv)
    {
        return 255U;
    }
    if (amplitude_centi_mv <= minimum_centi_mv)
    {
        return HMI_SPECTRUM_MIN_VISIBLE_AMP;
    }

    mapped =
        (uint32_t)HMI_SPECTRUM_MIN_VISIBLE_AMP +
        (uint32_t)(
            ((uint64_t)(amplitude_centi_mv - minimum_centi_mv) *
             (uint64_t)(255U - HMI_SPECTRUM_MIN_VISIBLE_AMP) +
             ((uint64_t)(maximum_centi_mv - minimum_centi_mv) / 2ULL)) /
            (uint64_t)(maximum_centi_mv - minimum_centi_mv));
    return (mapped > 255UL) ? 255U : (uint8_t)mapped;
}

static void HmiPanel_SortComponentsByFrequency(
    HmiPanelSpectrumComponent *components,
    uint8_t count)
{
    uint8_t index;

    for (index = 1U; index < count; index++)
    {
        HmiPanelSpectrumComponent value = components[index];
        uint8_t position = index;

        while ((position > 0U) &&
               (components[position - 1U].frequencyHz >
                value.frequencyHz))
        {
            components[position] = components[position - 1U];
            position--;
        }
        components[position] = value;
    }
}

static uint8_t HmiPanel_SendPoint(uint8_t value)
{
    char command[32];
    int written;

    written = snprintf(command,
                       sizeof(command),
                       "add %u,%u,%u",
                       (unsigned int)HMI_PANEL_WAVEFORM_OBJ_ID,
                       (unsigned int)HMI_WAVEFORM_CHANNEL,
                       (unsigned int)HmiPanel_ScalePoint(value));
    if ((written > 0) && ((size_t)written < sizeof(command)))
    {
        return HmiPanel_SendCommand(command);
    }
    return 0U;
}

static void HmiPanel_ScheduleDrawMode(
    const uint8_t *points,
    uint16_t count,
    uint8_t atomic_refresh)
{
    if (count > HMI_PANEL_MAX_DRAW_POINTS)
    {
        count = HMI_PANEL_MAX_DRAW_POINTS;
    }

    if ((points != NULL) && (count > 0U))
    {
        memcpy(s_DrawPoints, points, count);
    }

    s_DrawPointCount = ((points != NULL) ? count : 0U);
    s_DrawPointIndex = 0U;
    s_DrawClearPending = 1U;
    s_DrawAtomicRefresh = atomic_refresh;
    HmiPanel_ScheduleSpectrumLabels(NULL, 0U);
}

static void HmiPanel_ScheduleDraw(
    const uint8_t *points,
    uint16_t count)
{
    HmiPanel_ScheduleDrawMode(points, count, 0U);
}

static void HmiPanel_ScheduleAtomicDraw(
    const uint8_t *points,
    uint16_t count)
{
    HmiPanel_ScheduleDrawMode(points, count, 1U);
}

static void HmiPanel_FormatVoltage(
    char *text,
    size_t text_size,
    uint32_t centi_millivolts)
{
    if ((text == NULL) || (text_size == 0U))
    {
        return;
    }

    (void)snprintf(text,
                   text_size,
                   "%lu.%02lumV",
                   (unsigned long)(centi_millivolts / 100U),
                   (unsigned long)(centi_millivolts % 100U));
}

static void HmiPanel_FormatFrequency(
    char *text,
    size_t text_size,
    uint32_t frequency_hz)
{
    if ((text == NULL) || (text_size == 0U))
    {
        return;
    }

    if (frequency_hz >= 1000000U)
    {
        (void)snprintf(
            text,
            text_size,
            "%lu.%03luMHz",
            (unsigned long)(frequency_hz / 1000000U),
            (unsigned long)((frequency_hz % 1000000U) / 1000U));
    }
    else if (frequency_hz >= 1000U)
    {
        (void)snprintf(text,
                       text_size,
                       "%lu.%03lukHz",
                       (unsigned long)(frequency_hz / 1000U),
                       (unsigned long)(frequency_hz % 1000U));
    }
    else
    {
        (void)snprintf(text,
                       text_size,
                       "%luHz",
                       (unsigned long)frequency_hz);
    }
}

static void HmiPanel_SendParamTexts(void)
{
    char text[32];

    if (s_ParamsValid == 0U)
    {
        HmiPanel_SetText("t6", "--");
        HmiPanel_SetText("t7", "--");
        HmiPanel_SetText("t8", "--");
        return;
    }

    HmiPanel_FormatVoltage(
        text,
        sizeof(text),
        s_Params.vppCentiMv);
    HmiPanel_SetText("t6", text);
    HmiPanel_FormatVoltage(
        text,
        sizeof(text),
        s_Params.vrmsCentiMv);
    HmiPanel_SetText("t7", text);
    HmiPanel_FormatFrequency(text,
                             sizeof(text),
                             s_Params.fundamentalHz);
    HmiPanel_SetText("t8", text);
}

static void HmiPanel_SendComponentTexts(void)
{
    static const char *const frequency_objects[
        HMI_PANEL_MAX_COMPONENTS] = {"t0", "t2", "t4"};
    static const char *const amplitude_objects[
        HMI_PANEL_MAX_COMPONENTS] = {"t1", "t3", "t5"};
    char frequency_text[24];
    char amplitude_text[24];
    uint8_t index;

    for (index = 0U;
         index < HMI_PANEL_MAX_COMPONENTS;
         index++)
    {
        if (index < s_ComponentCount)
        {
            HmiPanel_FormatFrequency(
                frequency_text,
                sizeof(frequency_text),
                s_Components[index].frequencyHz);
            HmiPanel_FormatVoltage(
                amplitude_text,
                sizeof(amplitude_text),
                s_Components[index].amplitudeCentiMv);
            HmiPanel_SetText(frequency_objects[index], frequency_text);
            HmiPanel_SetText(amplitude_objects[index], amplitude_text);
        }
        else
        {
            HmiPanel_SetText(frequency_objects[index], "");
            HmiPanel_SetText(amplitude_objects[index], "");
        }
    }
}

static uint8_t HmiPanel_NormalizeInt16(
    const int16_t *samples,
    uint16_t count,
    uint8_t *points,
    uint16_t *point_count)
{
    int16_t minimum;
    int16_t maximum;
    uint16_t source_index;
    uint16_t output_index;
    const uint16_t output_span =
        HMI_PANEL_MAX_DRAW_POINTS - 1U;

    if (point_count != NULL)
    {
        *point_count = 0U;
    }
    if ((samples == NULL) || (count == 0U) ||
        (points == NULL) || (point_count == NULL))
    {
        return 0U;
    }
    if (HMI_PANEL_MAX_DRAW_POINTS <= 1U)
    {
        return 0U;
    }

    minimum = samples[0];
    maximum = samples[0];
    for (source_index = 1U; source_index < count; source_index++)
    {
        if (samples[source_index] < minimum)
        {
            minimum = samples[source_index];
        }
        if (samples[source_index] > maximum)
        {
            maximum = samples[source_index];
        }
    }

    /*
     * ds_final1.HMI的s0宽413点。把完整输入区间（含首尾）线性重采样
     * 到全部413列，避免左右留白。实机s0的显示顺序与add发送数组镜像，
     * 因此写入时反向存放，使屏幕左侧从输入波形的正向起点开始。
     */
    for (output_index = 0U;
         output_index < HMI_PANEL_MAX_DRAW_POINTS;
         output_index++)
    {
        uint32_t source_numerator =
            (uint32_t)output_index * (uint32_t)(count - 1U);
        uint16_t left =
            (uint16_t)(source_numerator / output_span);
        uint16_t right =
            (left + 1U < count) ? (uint16_t)(left + 1U) : left;
        uint16_t fraction =
            (uint16_t)(source_numerator % output_span);
        int32_t weighted =
            (int32_t)samples[left] *
                (int32_t)(output_span - fraction) +
            (int32_t)samples[right] * (int32_t)fraction;
        int32_t value;
        uint8_t point = 128U;

        weighted += (weighted >= 0L) ?
            (int32_t)(output_span / 2U) :
            -(int32_t)(output_span / 2U);
        value = weighted / (int32_t)output_span;

        if (maximum != minimum)
        {
            int32_t scaled =
                (value - (int32_t)minimum) *
                255L;
            scaled +=
                ((int32_t)maximum - (int32_t)minimum) / 2L;
            scaled /= ((int32_t)maximum - (int32_t)minimum);
            if (scaled < 0L)
            {
                scaled = 0L;
            }
            else if (scaled > 255L)
            {
                scaled = 255L;
            }
            point = (uint8_t)scaled;
        }
        points[HMI_PANEL_MAX_DRAW_POINTS - 1U - output_index] =
            point;
    }

    *point_count = HMI_PANEL_MAX_DRAW_POINTS;
    return 1U;
}

static HmiPanelButton HmiPanel_ButtonFromFrame(
    const uint8_t *frame)
{
    uint8_t command = 0xFFU;

    if ((frame == NULL) ||
        (frame[0] != 0x55U) ||
        (frame[1] != 0x01U) ||
        (frame[2] != 0x0DU) ||
        (frame[7] != 0x0AU))
    {
        return HMI_PANEL_BUTTON_NONE;
    }

    if ((frame[3] == 0U) &&
        (frame[4] == 0U) &&
        (frame[5] == 0U))
    {
        command = frame[6];
    }
    else if ((frame[4] == 0U) &&
             (frame[5] == 0U) &&
             (frame[6] == 0U))
    {
        command = frame[3];
    }

    switch (command)
    {
        case 0U:
            return HMI_PANEL_BUTTON_SINGLE_PERIOD;
        case 1U:
            return HMI_PANEL_BUTTON_THREE_PERIODS;
        case 2U:
            return HMI_PANEL_BUTTON_SPECTRUM;
        case 3U:
            return HMI_PANEL_BUTTON_PARAMS;
        case 4U:
            return HMI_PANEL_BUTTON_CALIBRATION_A;
        case 5U:
            return HMI_PANEL_BUTTON_CALIBRATION_B;
        default:
            return HMI_PANEL_BUTTON_NONE;
    }
}

static void HmiPanel_ParseByte(uint8_t byte)
{
    HmiPanelButton button;

    if ((s_RxIndex == 0U) && (byte != 0x55U))
    {
        return;
    }

    s_RxFrame[s_RxIndex++] = byte;
    if (s_RxIndex < HMI_RX_FRAME_LEN)
    {
        return;
    }

    button = HmiPanel_ButtonFromFrame(s_RxFrame);
    if (button != HMI_PANEL_BUTTON_NONE)
    {
        s_PendingButton = button;
        s_ButtonReady = 1U;
    }
    s_RxIndex = 0U;
}

void HmiPanel_Init(UART_HandleTypeDef *uart)
{
    s_Uart = uart;
    s_RxByte = 0U;
    s_RxIndex = 0U;
    s_PendingButton = HMI_PANEL_BUTTON_NONE;
    s_ButtonReady = 0U;
    s_RxErrorCount = 0UL;
    s_ActiveView = HMI_PANEL_VIEW_SINGLE_PERIOD;
    memset(&s_Params, 0, sizeof(s_Params));
    s_ParamsValid = 0U;
    memset(s_Components, 0, sizeof(s_Components));
    s_ComponentCount = 0U;
    s_SpectrumMaxDisplayFreqHz = 0UL;
    s_SinglePeriodPointCount = 0U;
    s_SinglePeriodValid = 0U;
    s_ThreePeriodPointCount = 0U;
    s_ThreePeriodValid = 0U;
    s_DrawPointCount = 0U;
    s_DrawPointIndex = 0U;
    s_DrawClearPending = 0U;
    s_DrawAtomicRefresh = 0U;
    s_DrawRefreshStopped = 0U;
    memset(s_PendingSpectrumLabels,
           0,
           sizeof(s_PendingSpectrumLabels));
    s_PendingSpectrumLabelCount = 0U;
    s_PendingSpectrumLabelIndex = 0U;
    s_SpectrumLabelClearPending = 0U;
    s_SpectrumLabelUpdatePending = 0U;
    memset(s_DisplayedSpectrumLabels,
           0,
           sizeof(s_DisplayedSpectrumLabels));
    s_DisplayedSpectrumLabelCount = 0U;
    s_DisplayedSpectrumLabelsValid = 0U;
    HmiPanel_StartReceive();
}

void HmiPanel_ShowBoot(void)
{
    (void)HmiPanel_SendCommand("bkcmd=0");
    (void)HmiPanel_SendCommand("page main");
    HmiPanel_ShowNoSignal();
}

void HmiPanel_ShowNoSignal(void)
{
    memset(&s_Params, 0, sizeof(s_Params));
    s_ParamsValid = 0U;
    memset(s_Components, 0, sizeof(s_Components));
    s_ComponentCount = 0U;
    s_SpectrumMaxDisplayFreqHz = 0UL;
    s_SinglePeriodPointCount = 0U;
    s_SinglePeriodValid = 0U;
    s_ThreePeriodPointCount = 0U;
    s_ThreePeriodValid = 0U;

    HmiPanel_SendParamTexts();
    HmiPanel_SendComponentTexts();
    HmiPanel_ScheduleDraw(NULL, 0U);
}

void HmiPanel_RequestView(HmiPanelView view)
{
    if (view > HMI_PANEL_VIEW_PARAMS)
    {
        return;
    }

    s_ActiveView = view;
    switch (view)
    {
        case HMI_PANEL_VIEW_SINGLE_PERIOD:
            if (s_SinglePeriodValid != 0U)
            {
                HmiPanel_ScheduleAtomicDraw(
                    s_SinglePeriodPoints,
                    s_SinglePeriodPointCount);
            }
            else
            {
                HmiPanel_ScheduleDraw(NULL, 0U);
            }
            break;

        case HMI_PANEL_VIEW_THREE_PERIODS:
            if (s_ThreePeriodValid != 0U)
            {
                HmiPanel_ScheduleAtomicDraw(
                    s_ThreePeriodPoints,
                    s_ThreePeriodPointCount);
            }
            else
            {
                HmiPanel_ScheduleDraw(NULL, 0U);
            }
            break;

        case HMI_PANEL_VIEW_SPECTRUM:
            /*
             * 频谱图文由GHmiAdapter的快照请求统一发布。这里只取消旧绘图，
             * 避免先显示HmiPanel中的旧缓存再立即被最新快照覆盖。
             */
            HmiPanel_ScheduleDraw(NULL, 0U);
            break;

        case HMI_PANEL_VIEW_PARAMS:
            HmiPanel_SendParamTexts();
            HmiPanel_ScheduleDraw(NULL, 0U);
            break;

        default:
            break;
    }
}

HmiPanelView HmiPanel_GetActiveView(void)
{
    return s_ActiveView;
}

uint8_t HmiPanel_GetAndClearButton(HmiPanelButton *button)
{
    uint32_t primask;
    uint8_t ready;

    if (button == NULL)
    {
        return 0U;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    ready = s_ButtonReady;
    if (ready != 0U)
    {
        *button = s_PendingButton;
        s_PendingButton = HMI_PANEL_BUTTON_NONE;
        s_ButtonReady = 0U;
    }
    __set_PRIMASK(primask);
    return ready;
}

void HmiPanel_SetSignalParams(
    const HmiPanelSignalParams *params)
{
    if (params == NULL)
    {
        return;
    }

    s_Params = *params;
    s_ParamsValid = 1U;
    if (s_ActiveView == HMI_PANEL_VIEW_PARAMS)
    {
        HmiPanel_SendParamTexts();
    }
}

void HmiPanel_SetSpectrumComponents(
    const HmiPanelSpectrumComponent *components,
    uint8_t count)
{
    if (count > HMI_PANEL_MAX_COMPONENTS)
    {
        count = HMI_PANEL_MAX_COMPONENTS;
    }
    if ((components == NULL) && (count > 0U))
    {
        return;
    }

    memset(s_Components, 0, sizeof(s_Components));
    if (count > 0U)
    {
        memcpy(s_Components,
               components,
               (size_t)count * sizeof(s_Components[0]));
        HmiPanel_SortComponentsByFrequency(
            s_Components,
            count);
    }
    s_ComponentCount = count;

    if (s_ActiveView == HMI_PANEL_VIEW_SPECTRUM)
    {
        HmiPanel_SendComponentTexts();
    }
}

void HmiPanel_UpdateMeasurement(
    const HmiPanelSignalParams *params,
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz)
{
    if (params != NULL)
    {
        HmiPanel_SetSignalParams(params);
    }
    HmiPanel_SetSpectrumComponents(components, count);
    s_SpectrumMaxDisplayFreqHz = maxDisplayFreqHz;

    if (s_ActiveView == HMI_PANEL_VIEW_SPECTRUM)
    {
        HmiPanel_DrawSpectrumComponents(
            s_Components,
            s_ComponentCount,
            s_SpectrumMaxDisplayFreqHz);
    }
}

void HmiPanel_UpdateTimeWaveformInt16(
    HmiPanelView view,
    const int16_t *samples,
    uint16_t count)
{
    uint8_t *target_points;
    uint16_t *target_count;
    uint8_t *target_valid;

    if (view == HMI_PANEL_VIEW_SINGLE_PERIOD)
    {
        target_points = s_SinglePeriodPoints;
        target_count = &s_SinglePeriodPointCount;
        target_valid = &s_SinglePeriodValid;
    }
    else if (view == HMI_PANEL_VIEW_THREE_PERIODS)
    {
        target_points = s_ThreePeriodPoints;
        target_count = &s_ThreePeriodPointCount;
        target_valid = &s_ThreePeriodValid;
    }
    else
    {
        return;
    }

    *target_valid = HmiPanel_NormalizeInt16(
        samples,
        count,
        target_points,
        target_count);
    if (s_ActiveView == view)
    {
        if (*target_valid != 0U)
        {
            HmiPanel_ScheduleAtomicDraw(
                target_points,
                *target_count);
        }
        else
        {
            HmiPanel_ScheduleDraw(NULL, 0U);
        }
    }
}

void HmiPanel_DrawSpectrumComponents(
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz)
{
    HmiPanelSpectrumComponent
        ordered[HMI_PANEL_MAX_COMPONENTS];
    HmiPanelSpectrumLabel
        labels[HMI_PANEL_MAX_COMPONENTS];
    uint32_t maximum_frequency = maxDisplayFreqHz;
    uint32_t minimum_amplitude = 0xFFFFFFFFUL;
    uint32_t maximum_amplitude = 0UL;
    uint16_t spectrum_start =
        HMI_SPECTRUM_X_MARGIN_POINTS;
    uint16_t spectrum_end =
        HMI_PANEL_MAX_DRAW_POINTS - 1U -
        HMI_SPECTRUM_X_MARGIN_POINTS;
    uint16_t spectrum_width;
    uint8_t label_count = 0U;
    uint8_t index;

    s_SpectrumMaxDisplayFreqHz = maxDisplayFreqHz;
    memset(labels, 0, sizeof(labels));

    if (count > HMI_PANEL_MAX_COMPONENTS)
    {
        count = HMI_PANEL_MAX_COMPONENTS;
    }
    if ((components == NULL) || (count == 0U))
    {
        HmiPanel_ScheduleAtomicDraw(NULL, 0U);
        HmiPanel_ScheduleSpectrumLabels(NULL, 0U);
        return;
    }

    memset(s_WorkPoints,
           HMI_SPECTRUM_CURVE_BASELINE,
           sizeof(s_WorkPoints));
    for (index = 0U; index < count; index++)
    {
        ordered[index] = components[index];
    }
    HmiPanel_SortComponentsByFrequency(ordered, count);

    for (index = 0U; index < count; index++)
    {
        if ((maxDisplayFreqHz == 0UL) &&
            (ordered[index].frequencyHz > maximum_frequency))
        {
            maximum_frequency = ordered[index].frequencyHz;
        }
    }

    if (maxDisplayFreqHz == 0UL)
    {
        uint32_t margin = maximum_frequency / 5UL;

        if ((0xFFFFFFFFUL - maximum_frequency) > margin)
        {
            maximum_frequency += margin;
        }
    }
    if (maximum_frequency == 0UL)
    {
        maximum_frequency = 1UL;
    }

    for (index = 0U; index < count; index++)
    {
        if ((ordered[index].frequencyHz <= maximum_frequency) &&
            (ordered[index].amplitudeCentiMv > 0UL))
        {
            if (ordered[index].amplitudeCentiMv <
                minimum_amplitude)
            {
                minimum_amplitude =
                    ordered[index].amplitudeCentiMv;
            }
            if (ordered[index].amplitudeCentiMv >
                maximum_amplitude)
            {
                maximum_amplitude =
                    ordered[index].amplitudeCentiMv;
            }
        }
    }
    if ((maximum_amplitude == 0UL) ||
        (minimum_amplitude == 0xFFFFFFFFUL) ||
        (spectrum_end <= spectrum_start))
    {
        HmiPanel_ScheduleAtomicDraw(
            s_WorkPoints,
            HMI_PANEL_MAX_DRAW_POINTS);
        HmiPanel_ScheduleSpectrumLabels(NULL, 0U);
        return;
    }
    spectrum_width = (uint16_t)(spectrum_end - spectrum_start);

    for (index = 0U; index < count; index++)
    {
        uint32_t x;
        uint8_t amplitude;

        if (ordered[index].frequencyHz > maximum_frequency)
        {
            continue;
        }

        x =
            (uint32_t)spectrum_start +
            (uint32_t)(
                ((uint64_t)ordered[index].frequencyHz *
                 (uint64_t)spectrum_width +
                 ((uint64_t)maximum_frequency / 2ULL)) /
                (uint64_t)maximum_frequency);
        if (x > spectrum_end)
        {
            x = spectrum_end;
        }

        if ((ordered[index].amplitudeCentiMv > 0UL) &&
            (label_count < HMI_PANEL_MAX_COMPONENTS))
        {
            labels[label_count].anchorX = (uint16_t)(
                HMI_SPECTRUM_LABEL_X_MIN + x);
            HmiPanel_FormatSpectrumLabel(
                &labels[label_count],
                (s_ParamsValid != 0U) ?
                    s_Params.fundamentalHz : 0UL,
                ordered[index].frequencyHz);
            label_count++;
        }

        /*
         * ds_final1的s0接收add后横向显示顺序与发送数组镜像。
         * 先按低频到高频计算逻辑位置，再镜像发送下标。
         */
        x = (uint32_t)(HMI_PANEL_MAX_DRAW_POINTS - 1U) - x;
        amplitude = HmiPanel_MapSpectrumAmplitude(
            ordered[index].amplitudeCentiMv,
            minimum_amplitude,
            maximum_amplitude);
        if (amplitude > s_WorkPoints[x])
        {
            s_WorkPoints[x] = amplitude;
        }
    }

    HmiPanel_LayoutSpectrumLabels(labels, label_count);
    HmiPanel_ScheduleAtomicDraw(
        s_WorkPoints,
        HMI_PANEL_MAX_DRAW_POINTS);
    HmiPanel_ScheduleSpectrumLabels(labels, label_count);
}

void HmiPanel_UpdateSpectrum(
    const HmiPanelSpectrumComponent *components,
    uint8_t count,
    uint32_t maxDisplayFreqHz)
{
    HmiPanel_SetSpectrumComponents(components, count);
    s_SpectrumMaxDisplayFreqHz = maxDisplayFreqHz;
    if (s_ActiveView == HMI_PANEL_VIEW_SPECTRUM)
    {
        HmiPanel_DrawSpectrumComponents(
            s_Components,
            s_ComponentCount,
            s_SpectrumMaxDisplayFreqHz);
    }
}

void HmiPanel_DrawWaveformBytes(
    const uint8_t *points,
    uint16_t count)
{
    uint16_t step;
    uint16_t source_index;
    uint16_t output_index = 0U;

    if ((points == NULL) || (count == 0U))
    {
        HmiPanel_ScheduleDraw(NULL, 0U);
        return;
    }

    step = (count > HMI_PANEL_MAX_DRAW_POINTS) ?
        (uint16_t)((count + HMI_PANEL_MAX_DRAW_POINTS - 1U) /
                   HMI_PANEL_MAX_DRAW_POINTS) :
        1U;
    for (source_index = 0U;
         (source_index < count) &&
         (output_index < HMI_PANEL_MAX_DRAW_POINTS);
         source_index = (uint16_t)(source_index + step))
    {
        s_WorkPoints[output_index++] = points[source_index];
    }
    HmiPanel_ScheduleDraw(s_WorkPoints, output_index);
}

void HmiPanel_DrawWaveformInt16(
    const int16_t *samples,
    uint16_t count)
{
    uint16_t point_count;

    if (HmiPanel_NormalizeInt16(samples,
                                count,
                                s_WorkPoints,
                                &point_count) != 0U)
    {
        HmiPanel_ScheduleDraw(s_WorkPoints, point_count);
    }
    else
    {
        HmiPanel_ScheduleDraw(NULL, 0U);
    }
}

void HmiPanel_DrawSpectrumBytes(
    const uint8_t *bins,
    uint16_t count)
{
    HmiPanel_DrawWaveformBytes(bins, count);
}

void HmiPanel_ProcessTx(void)
{
    uint8_t sent = 0U;

    if ((s_DrawRefreshStopped != 0U) &&
        (s_DrawAtomicRefresh == 0U))
    {
        if (HmiPanel_SendCommand("ref_star") == 0U)
        {
            return;
        }
        s_DrawRefreshStopped = 0U;
    }

    if ((s_DrawAtomicRefresh != 0U) &&
        (s_DrawRefreshStopped == 0U))
    {
        if (s_DrawClearPending == 0U)
        {
            return;
        }
        if (HmiPanel_SendCommand("ref_stop") == 0U)
        {
            return;
        }
        s_DrawRefreshStopped = 1U;
    }

    if (s_DrawClearPending != 0U)
    {
        if (HmiPanel_SendClearWaveform() == 0U)
        {
            return;
        }
        s_DrawClearPending = 0U;
    }

    while ((sent < HMI_TX_POINTS_PER_CALL) &&
           (s_DrawPointIndex < s_DrawPointCount))
    {
        if (HmiPanel_SendPoint(
                s_DrawPoints[s_DrawPointIndex]) == 0U)
        {
            return;
        }
        s_DrawPointIndex++;
        sent++;
    }

    if ((s_DrawPointIndex >= s_DrawPointCount) &&
        (s_SpectrumLabelUpdatePending != 0U))
    {
        if (s_SpectrumLabelClearPending != 0U)
        {
            if (HmiPanel_SendSpectrumLabelClear() == 0U)
            {
                return;
            }
            s_SpectrumLabelClearPending = 0U;
            if (s_PendingSpectrumLabelCount == 0U)
            {
                HmiPanel_CommitSpectrumLabels();
            }
        }

        if ((s_SpectrumLabelUpdatePending != 0U) &&
            (s_PendingSpectrumLabelIndex <
             s_PendingSpectrumLabelCount))
        {
            if (HmiPanel_SendSpectrumLabel(
                    &s_PendingSpectrumLabels[
                        s_PendingSpectrumLabelIndex]) == 0U)
            {
                return;
            }
            s_PendingSpectrumLabelIndex++;
            if (s_PendingSpectrumLabelIndex >=
                s_PendingSpectrumLabelCount)
            {
                HmiPanel_CommitSpectrumLabels();
            }
            else
            {
                return;
            }
        }
    }

    if ((s_DrawRefreshStopped != 0U) &&
        (s_DrawPointIndex >= s_DrawPointCount) &&
        (HmiPanel_SendCommand("ref_star") != 0U))
    {
        s_DrawRefreshStopped = 0U;
    }
}

void HmiPanel_OnUartRxComplete(UART_HandleTypeDef *huart)
{
    if ((s_Uart == NULL) || (huart != s_Uart))
    {
        return;
    }

    HmiPanel_ParseByte(s_RxByte);
    HmiPanel_StartReceive();
}

void HmiPanel_OnUartError(UART_HandleTypeDef *huart)
{
    if ((s_Uart == NULL) || (huart != s_Uart))
    {
        return;
    }

    s_RxErrorCount++;
    s_RxIndex = 0U;
    __HAL_UART_CLEAR_OREFLAG(huart);
    __HAL_UART_CLEAR_FEFLAG(huart);
    __HAL_UART_CLEAR_NEFLAG(huart);
    HmiPanel_StartReceive();
}
