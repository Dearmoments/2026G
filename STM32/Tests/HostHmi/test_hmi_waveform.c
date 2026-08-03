#include "GHmiAdapter.h"
#include "GSignalFlow.h"
#include "HmiPanel.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_PI                 3.14159265358979323846
#define TEST_INPUT_COUNT        256U
#define TEST_MAX_COMMAND        160U
#define TEST_MAX_TEXT_COMMANDS  16U
#define TEST_MAX_LABEL_COMMANDS HMI_PANEL_MAX_COMPONENTS
#define TEST_WAVEFORM_LAST      (HMI_PANEL_MAX_DRAW_POINTS - 1U)
#define TEST_LABEL_X_MIN        365U
#define TEST_LABEL_X_MAX        778U
#define TEST_LABEL_Y            430U
#define TEST_LABEL_HEIGHT       35U
#define TEST_LABEL_MIN_GAP      1U

#define TEST_LABEL_COMPONENT       "\xB7\xD6\xC1\xBF"
#define TEST_LABEL_BASE            "\xBB\xF9\xB2\xA8"
#define TEST_LABEL_HARMONIC_SUFFIX "\xB4\xCE\xD0\xB3\xB2\xA8"

static uint8_t s_DisplayPoints[HMI_PANEL_MAX_DRAW_POINTS];
static uint16_t s_DisplayPointCount;
static uint16_t s_ClearCount;
static uint16_t s_RefreshStopCount;
static uint16_t s_RefreshStartCount;
static char s_TextCommands[TEST_MAX_TEXT_COMMANDS][TEST_MAX_COMMAND];
static uint8_t s_TextCommandCount;
static char s_LabelCommands[
    TEST_MAX_LABEL_COMMANDS][TEST_MAX_COMMAND];
static uint8_t s_LabelCommandCount;
static uint8_t s_LabelClearCount;
static uint8_t s_RefreshStartAfterLabels;
static uint8_t *s_RxTarget;
static uint32_t s_FakeTick;
static uint32_t s_FakeMeasurementVersion;
static uint32_t s_FakeWaveformVersion;
static uint8_t s_RequestedCycles;
static GMeasurementCalibrationProfile s_RequestedCalibrationProfile;
static uint8_t s_CalibrationRequestCount;
static GMeasurementResult s_FakeMeasurement;
static GMeasurementWaveform s_FakeWaveform;

static uint8_t ScaleExpected(uint8_t value)
{
    uint16_t scaled = 20U;

    scaled += ((uint16_t)value * 215U) / 255U;
    return (uint8_t)scaled;
}

static void ResetCapture(void)
{
    memset(s_DisplayPoints, 0, sizeof(s_DisplayPoints));
    memset(s_TextCommands, 0, sizeof(s_TextCommands));
    memset(s_LabelCommands, 0, sizeof(s_LabelCommands));
    s_DisplayPointCount = 0U;
    s_ClearCount = 0U;
    s_RefreshStopCount = 0U;
    s_RefreshStartCount = 0U;
    s_TextCommandCount = 0U;
    s_LabelCommandCount = 0U;
    s_LabelClearCount = 0U;
    s_RefreshStartAfterLabels = 0U;
}

static uint8_t HasTextCommand(const char *expected)
{
    uint8_t index;

    for (index = 0U; index < s_TextCommandCount; index++)
    {
        if (strcmp(s_TextCommands[index], expected) == 0)
        {
            return 1U;
        }
    }
    return 0U;
}

static uint8_t CountTextCommand(const char *expected)
{
    uint8_t count = 0U;
    uint8_t index;

    for (index = 0U; index < s_TextCommandCount; index++)
    {
        if (strcmp(s_TextCommands[index], expected) == 0)
        {
            count++;
        }
    }
    return count;
}

static uint8_t LabelCommandHasText(
    uint8_t index,
    const char *text)
{
    if ((index >= s_LabelCommandCount) || (text == NULL))
    {
        return 0U;
    }
    return (strstr(s_LabelCommands[index], text) != NULL) ? 1U : 0U;
}

static uint8_t LabelsHaveValidLayout(void)
{
    uint32_t previous_right = 0UL;
    uint8_t index;

    for (index = 0U; index < s_LabelCommandCount; index++)
    {
        unsigned int x;
        unsigned int y;
        unsigned int width;
        unsigned int height;

        if (sscanf(s_LabelCommands[index],
                   "xstr %u,%u,%u,%u,",
                   &x,
                   &y,
                   &width,
                   &height) != 4)
        {
            return 0U;
        }
        if ((x < TEST_LABEL_X_MIN) ||
            (y != TEST_LABEL_Y) ||
            (width == 0U) ||
            (height != TEST_LABEL_HEIGHT) ||
            (((uint32_t)x + (uint32_t)width) >
             TEST_LABEL_X_MAX))
        {
            return 0U;
        }
        if ((index > 0U) &&
            ((uint32_t)x <
             (previous_right + TEST_LABEL_MIN_GAP)))
        {
            return 0U;
        }
        previous_right = (uint32_t)x + (uint32_t)width;
    }
    return 1U;
}

HAL_StatusTypeDef HAL_UART_Transmit(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size,
    uint32_t timeout)
{
    char command[TEST_MAX_COMMAND];
    unsigned int object_id;
    unsigned int channel;
    unsigned int value;

    (void)huart;
    (void)timeout;
    if ((size == 3U) &&
        (data[0] == 0xFFU) &&
        (data[1] == 0xFFU) &&
        (data[2] == 0xFFU))
    {
        return HAL_OK;
    }
    if (size >= TEST_MAX_COMMAND)
    {
        return HAL_ERROR;
    }

    memcpy(command, data, size);
    command[size] = '\0';
    if (sscanf(command,
               "add %u,%u,%u",
               &object_id,
               &channel,
               &value) == 3)
    {
        if ((object_id != HMI_PANEL_WAVEFORM_OBJ_ID) ||
            (channel != 0U) ||
            (value > 255U) ||
            (s_DisplayPointCount >= HMI_PANEL_MAX_DRAW_POINTS))
        {
            return HAL_ERROR;
        }
        s_DisplayPoints[s_DisplayPointCount++] = (uint8_t)value;
    }
    else if (strncmp(command, "cle ", 4U) == 0)
    {
        s_ClearCount++;
    }
    else if (strcmp(command, "ref_stop") == 0)
    {
        s_RefreshStopCount++;
    }
    else if (strcmp(command, "ref_star") == 0)
    {
        s_RefreshStartCount++;
        s_RefreshStartAfterLabels = s_LabelCommandCount;
    }
    else if (strcmp(command, "fill 365,422,413,58,0") == 0)
    {
        s_LabelClearCount++;
    }
    else if (strncmp(command, "xstr ", 5U) == 0)
    {
        if (s_LabelCommandCount >= TEST_MAX_LABEL_COMMANDS)
        {
            return HAL_ERROR;
        }
        memcpy(s_LabelCommands[s_LabelCommandCount],
               command,
               (size_t)size + 1U);
        s_LabelCommandCount++;
    }
    else if (s_TextCommandCount < TEST_MAX_TEXT_COMMANDS)
    {
        memcpy(s_TextCommands[s_TextCommandCount],
               command,
               (size_t)size + 1U);
        s_TextCommandCount++;
    }

    return HAL_OK;
}

uint32_t HAL_GetTick(void)
{
    return s_FakeTick;
}

HAL_StatusTypeDef HAL_UART_Receive_IT(
    UART_HandleTypeDef *huart,
    uint8_t *data,
    uint16_t size)
{
    (void)huart;
    if ((data == NULL) || (size != 1U))
    {
        return HAL_ERROR;
    }
    s_RxTarget = data;
    return HAL_OK;
}

uint32_t __get_PRIMASK(void)
{
    return 0U;
}

void __disable_irq(void)
{
}

void __set_PRIMASK(uint32_t primask)
{
    (void)primask;
}

uint8_t GSignalFlow_SetWaveformCycles(uint8_t cycles)
{
    if ((cycles != 1U) && (cycles != 3U))
    {
        return 0U;
    }
    s_RequestedCycles = cycles;
    return 1U;
}

uint8_t GSignalFlow_SetCalibrationProfile(
    GMeasurementCalibrationProfile profile)
{
    if ((profile != G_MEASUREMENT_CALIBRATION_PROFILE_A) &&
        (profile != G_MEASUREMENT_CALIBRATION_PROFILE_B))
    {
        return 0U;
    }
    s_RequestedCalibrationProfile = profile;
    s_CalibrationRequestCount++;
    return 1U;
}

const GMeasurementResult *GSignalFlow_GetLatestMeasurement(void)
{
    return &s_FakeMeasurement;
}

const GMeasurementWaveform *GSignalFlow_GetLatestWaveform(void)
{
    return &s_FakeWaveform;
}

uint32_t GSignalFlow_GetMeasurementVersion(void)
{
    return s_FakeMeasurementVersion;
}

uint32_t GSignalFlow_GetWaveformVersion(void)
{
    return s_FakeWaveformVersion;
}

static void GenerateCycles(
    int16_t *samples,
    uint8_t cycles)
{
    uint16_t index;

    for (index = 0U; index < TEST_INPUT_COUNT; index++)
    {
        double phase =
            2.0 * TEST_PI * (double)cycles * (double)index /
            (double)(TEST_INPUT_COUNT - 1U);
        double value = 12000.0 * sin(phase);

        samples[index] =
            (int16_t)((value >= 0.0) ? (value + 0.5) : (value - 0.5));
    }
}

static uint8_t GetVisualWavePoint(uint16_t x)
{
    return s_DisplayPoints[
        HMI_PANEL_MAX_DRAW_POINTS - 1U - x];
}

static uint8_t CountRisingCenterCrossings(void)
{
    uint8_t midpoint = ScaleExpected(128U);
    uint8_t crossings = 0U;
    uint16_t index;

    for (index = 1U;
         index <= TEST_WAVEFORM_LAST;
         index++)
    {
        if ((GetVisualWavePoint(index - 1U) < midpoint) &&
            (GetVisualWavePoint(index) >= midpoint))
        {
            crossings++;
        }
    }
    return crossings;
}

static int CheckCycles(
    HmiPanelView view,
    uint8_t cycles)
{
    int16_t samples[TEST_INPUT_COUNT];
    uint8_t minimum = 255U;
    uint8_t maximum = 0U;
    uint8_t midpoint = ScaleExpected(128U);
    uint8_t crossings;
    uint16_t calls = 0U;
    uint16_t index;

    GenerateCycles(samples, cycles);
    ResetCapture();
    HmiPanel_RequestView(view);
    HmiPanel_UpdateTimeWaveformInt16(
        view,
        samples,
        TEST_INPUT_COUNT);

    HmiPanel_ProcessTx();
    calls++;
    if ((s_RefreshStopCount != 1U) ||
        (s_RefreshStartCount != 0U) ||
        (s_ClearCount != 1U) ||
        (s_DisplayPointCount != 4U))
    {
        printf("FAIL %u-cycle TX start stop=%u start=%u "
               "clear=%u first_call=%u\n",
               (unsigned int)cycles,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount,
               (unsigned int)s_ClearCount,
               (unsigned int)s_DisplayPointCount);
        return 0;
    }

    while ((s_RefreshStartCount == 0U) &&
           (calls < 120U))
    {
        HmiPanel_ProcessTx();
        calls++;
    }

    for (index = 0U; index < s_DisplayPointCount; index++)
    {
        if (s_DisplayPoints[index] < minimum)
        {
            minimum = s_DisplayPoints[index];
        }
        if (s_DisplayPoints[index] > maximum)
        {
            maximum = s_DisplayPoints[index];
        }
    }
    crossings = CountRisingCenterCrossings();
    if ((s_RefreshStopCount != 1U) ||
        (s_RefreshStartCount != 1U) ||
        (s_DisplayPointCount != HMI_PANEL_MAX_DRAW_POINTS) ||
        (minimum != 20U) ||
        (maximum != 235U) ||
        (GetVisualWavePoint(0U) != midpoint) ||
        (GetVisualWavePoint(TEST_WAVEFORM_LAST) != midpoint) ||
        !(GetVisualWavePoint(1U) > midpoint) ||
        (crossings != cycles))
    {
        printf("FAIL %u-cycle stop/start=%u/%u count=%u "
               "range=%u..%u visual=%u/%u/%u crossings=%u calls=%u\n",
               (unsigned int)cycles,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount,
               (unsigned int)s_DisplayPointCount,
               (unsigned int)minimum,
               (unsigned int)maximum,
               (unsigned int)GetVisualWavePoint(0U),
               (unsigned int)GetVisualWavePoint(1U),
               (unsigned int)GetVisualWavePoint(TEST_WAVEFORM_LAST),
               (unsigned int)crossings,
               (unsigned int)calls);
        return 0;
    }

    printf("PASS %u-cycle atomically shows %u points "
           "full-width from a rising zero crossing\n",
           (unsigned int)cycles,
           (unsigned int)s_DisplayPointCount);
    return 1;
}

static int TestTextMappingAndSpectrum(void)
{
    static const HmiPanelSpectrumComponent components[] =
    {
        {5000UL, 16000UL},
        {1000UL, 12500UL},
        {3000UL, 32000UL}
    };
    HmiPanelSignalParams params =
    {
        25000UL,
        8840UL,
        40000UL
    };
    uint16_t calls = 0U;

    HmiPanel_SetSignalParams(&params);
    HmiPanel_SetSpectrumComponents(
        components,
        (uint8_t)(sizeof(components) / sizeof(components[0])));

    ResetCapture();
    HmiPanel_RequestView(HMI_PANEL_VIEW_PARAMS);
    if ((HasTextCommand("t6.txt=\"250.00mV\"") == 0U) ||
        (HasTextCommand("t7.txt=\"88.40mV\"") == 0U) ||
        (HasTextCommand("t8.txt=\"40.000kHz\"") == 0U))
    {
        printf("FAIL parameter text mapping\n");
        return 0;
    }

    ResetCapture();
    HmiPanel_RequestView(HMI_PANEL_VIEW_SPECTRUM);
    HmiPanel_UpdateSpectrum(
        components,
        (uint8_t)(sizeof(components) / sizeof(components[0])),
        0UL);
    if ((HasTextCommand("t0.txt=\"1.000kHz\"") == 0U) ||
        (HasTextCommand("t1.txt=\"125.00mV\"") == 0U) ||
        (HasTextCommand("t2.txt=\"3.000kHz\"") == 0U) ||
        (HasTextCommand("t3.txt=\"320.00mV\"") == 0U) ||
        (HasTextCommand("t4.txt=\"5.000kHz\"") == 0U) ||
        (HasTextCommand("t5.txt=\"160.00mV\"") == 0U))
    {
        printf("FAIL sorted spectrum text mapping\n");
        return 0;
    }

    while ((s_RefreshStartCount == 0U) &&
           (calls < 120U))
    {
        HmiPanel_ProcessTx();
        calls++;
    }
    if ((s_ClearCount != 1U) ||
        (s_DisplayPointCount != HMI_PANEL_MAX_DRAW_POINTS) ||
        (s_RefreshStopCount != 1U) ||
        (s_RefreshStartCount != 1U) ||
        (s_RefreshStartAfterLabels != 3U) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 3U) ||
        (LabelsHaveValidLayout() == 0U) ||
        (LabelCommandHasText(0U, TEST_LABEL_COMPONENT) == 0U) ||
        (LabelCommandHasText(1U, TEST_LABEL_COMPONENT) == 0U) ||
        (LabelCommandHasText(2U, TEST_LABEL_COMPONENT) == 0U) ||
        (s_DisplayPoints[0] != 20U) ||
        !(s_DisplayPoints[77U] > 20U) ||
        !(s_DisplayPoints[206U] > s_DisplayPoints[77U]) ||
        !(s_DisplayPoints[77U] > s_DisplayPoints[335U]))
    {
        printf("FAIL spectrum mirror/height count=%u "
               "stop/start=%u/%u labels=%u clear=%u "
               "values=%u/%u/%u baseline=%u\n",
               (unsigned int)s_DisplayPointCount,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount,
               (unsigned int)s_LabelCommandCount,
               (unsigned int)s_LabelClearCount,
               (unsigned int)s_DisplayPoints[77U],
               (unsigned int)s_DisplayPoints[206U],
               (unsigned int)s_DisplayPoints[335U],
               (unsigned int)s_DisplayPoints[0]);
        return 0;
    }

    printf("PASS t0..t8 mV mapping, mirrored spectrum and labels\n");
    return 1;
}

static int TestVoltageFormattingLimits(void)
{
    HmiPanelSignalParams params =
    {
        0UL,
        0xFFFFFFFFUL,
        500UL
    };

    HmiPanel_RequestView(HMI_PANEL_VIEW_PARAMS);
    ResetCapture();
    HmiPanel_SetSignalParams(&params);
    if ((HasTextCommand("t6.txt=\"0.00mV\"") == 0U) ||
        (HasTextCommand("t7.txt=\"42949672.95mV\"") == 0U))
    {
        printf("FAIL centi-mV zero/maximum formatting\n");
        return 0;
    }

    printf("PASS centi-mV zero and uint32 maximum formatting\n");
    return 1;
}

static int TestNoSignal(void)
{
    static const char *const expected[] =
    {
        "t0.txt=\"\"",
        "t1.txt=\"\"",
        "t2.txt=\"\"",
        "t3.txt=\"\"",
        "t4.txt=\"\"",
        "t5.txt=\"\"",
        "t6.txt=\"--\"",
        "t7.txt=\"--\"",
        "t8.txt=\"--\""
    };
    uint8_t index;

    ResetCapture();
    HmiPanel_ShowNoSignal();
    for (index = 0U;
         index < (uint8_t)(sizeof(expected) / sizeof(expected[0]));
         index++)
    {
        if (HasTextCommand(expected[index]) == 0U)
        {
            printf("FAIL no-signal command %s\n", expected[index]);
            return 0;
        }
    }

    HmiPanel_ProcessTx();
    if ((s_RefreshStopCount != 0U) ||
        (s_RefreshStartCount != 0U) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 0U) ||
        (s_ClearCount != 1U) ||
        (s_DisplayPointCount != 0U))
    {
        printf("FAIL no-signal stop/start=%u/%u "
               "label-clear=%u labels=%u clear=%u points=%u\n",
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount,
               (unsigned int)s_LabelClearCount,
               (unsigned int)s_LabelCommandCount,
               (unsigned int)s_ClearCount,
               (unsigned int)s_DisplayPointCount);
        return 0;
    }

    printf("PASS no-signal clears t0..t8 and s0\n");
    return 1;
}

static uint8_t InjectFrame(
    UART_HandleTypeDef *uart,
    const uint8_t *frame)
{
    uint8_t index;

    for (index = 0U; index < 8U; index++)
    {
        if (s_RxTarget == NULL)
        {
            return 0U;
        }
        *s_RxTarget = frame[index];
        HmiPanel_OnUartRxComplete(uart);
    }

    return 1U;
}

static uint8_t FeedFrame(
    UART_HandleTypeDef *uart,
    const uint8_t *frame)
{
    HmiPanelButton button = HMI_PANEL_BUTTON_NONE;

    if (InjectFrame(uart, frame) == 0U)
    {
        return HMI_PANEL_BUTTON_NONE;
    }
    return (HmiPanel_GetAndClearButton(&button) != 0U) ?
        (uint8_t)button :
        (uint8_t)HMI_PANEL_BUTTON_NONE;
}

static int TestButtonFrames(UART_HandleTypeDef *uart)
{
    static const uint8_t new_layout[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x01U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };
    static const uint8_t old_layout[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x00U,
        0x00U, 0x00U, 0x02U, 0x0AU
    };
    static const uint8_t calibration_a[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x04U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };
    static const uint8_t calibration_b[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x05U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };

    if ((FeedFrame(uart, new_layout) !=
         (uint8_t)HMI_PANEL_BUTTON_THREE_PERIODS) ||
        (FeedFrame(uart, old_layout) !=
         (uint8_t)HMI_PANEL_BUTTON_SPECTRUM) ||
        (FeedFrame(uart, calibration_a) !=
         (uint8_t)HMI_PANEL_BUTTON_CALIBRATION_A) ||
        (FeedFrame(uart, calibration_b) !=
         (uint8_t)HMI_PANEL_BUTTON_CALIBRATION_B))
    {
        printf("FAIL button frame compatibility\n");
        return 0;
    }

    printf("PASS view and calibration button command frames\n");
    return 1;
}

static int TestCalibrationButtonDispatch(UART_HandleTypeDef *uart)
{
    static const uint8_t calibration_a[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x04U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };
    static const uint8_t calibration_b[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x05U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };

    s_CalibrationRequestCount = 0U;
    s_RequestedCalibrationProfile =
        G_MEASUREMENT_CALIBRATION_PROFILE_A;
    GHmiAdapter_Init();

    if (InjectFrame(uart, calibration_a) == 0U)
    {
        printf("FAIL calibration A button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if ((s_CalibrationRequestCount != 1U) ||
        (s_RequestedCalibrationProfile !=
         G_MEASUREMENT_CALIBRATION_PROFILE_A))
    {
        printf("FAIL calibration A button dispatch\n");
        return 0;
    }

    if (InjectFrame(uart, calibration_b) == 0U)
    {
        printf("FAIL calibration B button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if ((s_CalibrationRequestCount != 2U) ||
        (s_RequestedCalibrationProfile !=
         G_MEASUREMENT_CALIBRATION_PROFILE_B))
    {
        printf("FAIL calibration B button dispatch\n");
        return 0;
    }

    printf("PASS calibration buttons dispatch profiles A and B\n");
    return 1;
}

static int TestStaticWaveformSnapshot(
    UART_HandleTypeDef *uart)
{
    static const uint8_t single_period_button[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x00U,
        0x00U, 0x00U, 0x00U, 0x0AU
    };
    uint16_t calls;

    memset(&s_FakeMeasurement, 0, sizeof(s_FakeMeasurement));
    memset(&s_FakeWaveform, 0, sizeof(s_FakeWaveform));
    s_FakeTick = 0UL;
    s_FakeMeasurementVersion = 0UL;
    s_FakeWaveformVersion = 0UL;
    s_RequestedCycles = 0U;
    HmiPanel_Init(uart);
    GHmiAdapter_Init();

    if ((InjectFrame(uart, single_period_button) == 0U))
    {
        printf("FAIL static snapshot button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if (s_RequestedCycles != 1U)
    {
        printf("FAIL static snapshot requested cycles=%u\n",
               (unsigned int)s_RequestedCycles);
        return 0;
    }

    GenerateCycles(s_FakeWaveform.points, 1U);
    s_FakeWaveform.valid = 1U;
    s_FakeWaveform.cycles = 1U;
    s_FakeWaveform.point_count = TEST_INPUT_COUNT;
    s_FakeWaveformVersion = 1UL;
    s_FakeTick = 1000UL;
    ResetCapture();
    GHmiAdapter_Process();
    for (calls = 0U;
         (calls < 120U) &&
         (s_DisplayPointCount < HMI_PANEL_MAX_DRAW_POINTS);
         calls++)
    {
        HmiPanel_ProcessTx();
    }
    if ((s_DisplayPointCount != HMI_PANEL_MAX_DRAW_POINTS) ||
        (s_ClearCount != 1U) ||
        (s_RefreshStopCount != 1U) ||
        (s_RefreshStartCount != 1U))
    {
        printf("FAIL initial static snapshot points=%u "
               "clear=%u stop/start=%u/%u\n",
               (unsigned int)s_DisplayPointCount,
               (unsigned int)s_ClearCount,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount);
        return 0;
    }

    ResetCapture();
    s_FakeWaveform.points[64U] = 1234;
    s_FakeWaveformVersion = 2UL;
    s_FakeTick = 3000UL;
    GHmiAdapter_Process();
    for (calls = 0U; calls < 8U; calls++)
    {
        HmiPanel_ProcessTx();
    }
    if ((s_DisplayPointCount != 0U) ||
        (s_ClearCount != 0U) ||
        (s_RefreshStopCount != 0U) ||
        (s_RefreshStartCount != 0U))
    {
        printf("FAIL static snapshot changed without button\n");
        return 0;
    }

    if (InjectFrame(uart, single_period_button) == 0U)
    {
        printf("FAIL static snapshot refresh injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    for (calls = 0U;
         (calls < 120U) &&
         (s_DisplayPointCount < HMI_PANEL_MAX_DRAW_POINTS);
         calls++)
    {
        HmiPanel_ProcessTx();
    }
    if ((s_DisplayPointCount != HMI_PANEL_MAX_DRAW_POINTS) ||
        (s_ClearCount != 1U) ||
        (s_RefreshStopCount != 1U) ||
        (s_RefreshStartCount != 1U))
    {
        printf("FAIL button snapshot refresh points=%u "
               "clear=%u stop/start=%u/%u\n",
               (unsigned int)s_DisplayPointCount,
               (unsigned int)s_ClearCount,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount);
        return 0;
    }

    printf("PASS waveform stays static until b0/b1 requests a snapshot\n");
    return 1;
}

static void SetFakeMeasurement(
    float vpp_mv,
    float vrms_mv,
    float amplitude_1_mv,
    float amplitude_3_mv,
    float amplitude_5_mv)
{
    memset(&s_FakeMeasurement, 0, sizeof(s_FakeMeasurement));
    s_FakeMeasurement.valid = 1U;
    s_FakeMeasurement.component_count = 3U;
    s_FakeMeasurement.fundamental_hz = 1000.0f;
    s_FakeMeasurement.upp_mv = vpp_mv;
    s_FakeMeasurement.urms_mv = vrms_mv;

    /* 故意按5、1、3次谐波乱序输入，验证图形和文本使用同一排序快照。 */
    s_FakeMeasurement.components[0].harmonic = 5U;
    s_FakeMeasurement.components[0].amplitude_mv =
        amplitude_5_mv;
    s_FakeMeasurement.components[1].harmonic = 1U;
    s_FakeMeasurement.components[1].amplitude_mv =
        amplitude_1_mv;
    s_FakeMeasurement.components[2].harmonic = 3U;
    s_FakeMeasurement.components[2].amplitude_mv =
        amplitude_3_mv;
}

static int CheckSpectrumSnapshotCommands(
    const char *amplitude_1,
    const char *amplitude_3,
    const char *amplitude_5)
{
    static const char *const frequencies[] =
    {
        "t0.txt=\"1.000kHz\"",
        "t2.txt=\"3.000kHz\"",
        "t4.txt=\"5.000kHz\""
    };
    const char *amplitudes[3];
    uint8_t index;

    amplitudes[0] = amplitude_1;
    amplitudes[1] = amplitude_3;
    amplitudes[2] = amplitude_5;
    for (index = 0U; index < 3U; index++)
    {
        if ((CountTextCommand(frequencies[index]) != 1U) ||
            (CountTextCommand(amplitudes[index]) != 1U))
        {
            return 0;
        }
    }
    return 1;
}

static int DrainAtomicSpectrum(void)
{
    uint16_t calls;

    for (calls = 0U;
         (calls < 120U) &&
         (s_RefreshStartCount == 0U);
         calls++)
    {
        HmiPanel_ProcessTx();
    }

    return ((s_DisplayPointCount == HMI_PANEL_MAX_DRAW_POINTS) &&
            (s_ClearCount == 1U) &&
            (s_RefreshStopCount == 1U) &&
            (s_RefreshStartCount == 1U)) ? 1 : 0;
}

static int TestSpectrumLabelClassification(void)
{
    static const HmiPanelSpectrumComponent components[] =
    {
        {3000UL, 30000UL},
        {1000UL, 10000UL},
        {2500UL, 20000UL}
    };
    HmiPanelSignalParams params =
    {
        10000UL,
        5000UL,
        1000UL
    };

    ResetCapture();
    HmiPanel_SetSignalParams(&params);
    HmiPanel_RequestView(HMI_PANEL_VIEW_SPECTRUM);
    HmiPanel_UpdateSpectrum(
        components,
        (uint8_t)(sizeof(components) / sizeof(components[0])),
        0UL);

    if ((DrainAtomicSpectrum() == 0) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 3U) ||
        (s_RefreshStartAfterLabels != 3U) ||
        (LabelsHaveValidLayout() == 0U) ||
        (LabelCommandHasText(0U, TEST_LABEL_BASE) == 0U) ||
        (LabelCommandHasText(1U, TEST_LABEL_COMPONENT) == 0U) ||
        (LabelCommandHasText(
             2U,
             "3" TEST_LABEL_HARMONIC_SUFFIX) == 0U))
    {
        printf("FAIL spectrum label classification "
               "labels=%u clear=%u stop/start=%u/%u "
               "start-after=%u\n",
               (unsigned int)s_LabelCommandCount,
               (unsigned int)s_LabelClearCount,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount,
               (unsigned int)s_RefreshStartAfterLabels);
        return 0;
    }

    printf("PASS spectrum labels classify base, harmonic and component\n");
    return 1;
}

static int TestStaticSpectrumSnapshot(
    UART_HandleTypeDef *uart)
{
    static const uint8_t spectrum_button[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x00U,
        0x00U, 0x00U, 0x02U, 0x0AU
    };
    static const uint8_t params_button[8] =
    {
        0x55U, 0x01U, 0x0DU, 0x00U,
        0x00U, 0x00U, 0x03U, 0x0AU
    };
    uint8_t version;
    uint16_t calls;

    memset(&s_FakeWaveform, 0, sizeof(s_FakeWaveform));
    s_FakeTick = 0UL;
    s_FakeMeasurementVersion = 0UL;
    s_FakeWaveformVersion = 0UL;
    HmiPanel_Init(uart);
    GHmiAdapter_Init();

    SetFakeMeasurement(
        154.886f,
        60.125f,
        125.0f,
        154.886f,
        60.125f);
    s_FakeMeasurementVersion = 1UL;
    ResetCapture();
    if (InjectFrame(uart, spectrum_button) == 0U)
    {
        printf("FAIL spectrum snapshot button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if ((CheckSpectrumSnapshotCommands(
             "t1.txt=\"125.00mV\"",
             "t3.txt=\"154.89mV\"",
             "t5.txt=\"60.13mV\"") == 0) ||
        (DrainAtomicSpectrum() == 0) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 3U) ||
        (s_RefreshStartAfterLabels != 3U))
    {
        printf("FAIL initial spectrum snapshot text=%u "
               "points=%u clear=%u stop/start=%u/%u\n",
               (unsigned int)s_TextCommandCount,
               (unsigned int)s_DisplayPointCount,
               (unsigned int)s_ClearCount,
               (unsigned int)s_RefreshStopCount,
               (unsigned int)s_RefreshStartCount);
        return 0;
    }

    /*
     * 活动频谱页连续收到新测量版本时只更新适配层缓存，不发送任何
     * t0..t5、cle、add或ref命令。
     */
    ResetCapture();
    for (version = 2U; version <= 3U; version++)
    {
        SetFakeMeasurement(
            250.0f,
            88.0f,
            200.0f + (float)version,
            175.556f,
            80.004f);
        s_FakeMeasurementVersion = version;
        s_FakeTick += 1000UL;
        GHmiAdapter_Process();
        for (calls = 0U; calls < 8U; calls++)
        {
            HmiPanel_ProcessTx();
        }
    }
    if ((s_TextCommandCount != 0U) ||
        (s_DisplayPointCount != 0U) ||
        (s_ClearCount != 0U) ||
        (s_LabelClearCount != 0U) ||
        (s_LabelCommandCount != 0U) ||
        (s_RefreshStopCount != 0U) ||
        (s_RefreshStartCount != 0U))
    {
        printf("FAIL spectrum changed without b2\n");
        return 0;
    }

    ResetCapture();
    if (InjectFrame(uart, spectrum_button) == 0U)
    {
        printf("FAIL spectrum refresh button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if ((CheckSpectrumSnapshotCommands(
             "t1.txt=\"203.00mV\"",
             "t3.txt=\"175.56mV\"",
             "t5.txt=\"80.00mV\"") == 0) ||
        (DrainAtomicSpectrum() == 0) ||
        (s_LabelClearCount != 0U) ||
        (s_LabelCommandCount != 0U))
    {
        printf("FAIL refreshed spectrum snapshot\n");
        return 0;
    }

    ResetCapture();
    s_FakeMeasurement.valid = 0U;
    s_FakeMeasurementVersion = 4UL;
    GHmiAdapter_Process();
    HmiPanel_ProcessTx();
    if ((HasTextCommand("t0.txt=\"\"") == 0U) ||
        (HasTextCommand("t5.txt=\"\"") == 0U) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 0U) ||
        (s_ClearCount != 1U) ||
        (s_DisplayPointCount != 0U))
    {
        printf("FAIL spectrum no-signal clear\n");
        return 0;
    }

    SetFakeMeasurement(
        154.886f,
        60.125f,
        125.0f,
        154.886f,
        60.125f);
    s_FakeMeasurementVersion = 5UL;
    ResetCapture();
    GHmiAdapter_Process();
    if ((CheckSpectrumSnapshotCommands(
             "t1.txt=\"125.00mV\"",
             "t3.txt=\"154.89mV\"",
             "t5.txt=\"60.13mV\"") == 0) ||
        (DrainAtomicSpectrum() == 0) ||
        (s_LabelClearCount != 1U) ||
        (s_LabelCommandCount != 3U) ||
        (s_RefreshStartAfterLabels != 3U))
    {
        printf("FAIL automatic spectrum recovery snapshot\n");
        return 0;
    }

    ResetCapture();
    if (InjectFrame(uart, params_button) == 0U)
    {
        printf("FAIL parameter button injection\n");
        return 0;
    }
    GHmiAdapter_Process();
    if ((CountTextCommand("t6.txt=\"154.89mV\"") != 1U) ||
        (CountTextCommand("t7.txt=\"60.13mV\"") != 1U))
    {
        printf("FAIL adapter centi-mV parameter rounding\n");
        return 0;
    }

    printf("PASS spectrum stays static, refreshes on b2/recovery, "
           "and preserves centi-mV rounding\n");
    return 1;
}

int main(void)
{
    UART_HandleTypeDef uart;
    int passed = 1;

    memset(&uart, 0, sizeof(uart));
    HmiPanel_Init(&uart);
    passed &= CheckCycles(HMI_PANEL_VIEW_SINGLE_PERIOD, 1U);
    passed &= CheckCycles(HMI_PANEL_VIEW_THREE_PERIODS, 3U);
    passed &= TestTextMappingAndSpectrum();
    passed &= TestVoltageFormattingLimits();
    passed &= TestNoSignal();
    passed &= TestButtonFrames(&uart);
    passed &= TestCalibrationButtonDispatch(&uart);
    passed &= TestStaticWaveformSnapshot(&uart);
    passed &= TestSpectrumLabelClassification();
    passed &= TestStaticSpectrumSnapshot(&uart);
    return passed ? 0 : 1;
}
