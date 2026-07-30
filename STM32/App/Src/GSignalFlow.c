#include "GSignalFlow.h"

#include "FpgaLink.h"
#include "GMeasurementCalibration.h"
#include "SpectrumAnalyzer.h"
#include "GSerial.h"
#include "stm32f4xx_hal.h"

#include <stdio.h>
#include <string.h>

#define G_FLOW_STATUS_POLL_MS       2U
#define G_FLOW_REPORT_PERIOD_MS     250U
#define G_FLOW_RETRY_PERIOD_MS      500U
#define G_FLOW_UART_TIMEOUT_MS      50U
#define G_FLOW_RESPONSE_LIMIT_MS    2000U
#define G_FLOW_WAVE_REPORT_DIVIDER  4U
#define G_FLOW_WAVE_DATA_PER_LINE   16U

typedef enum
{
    G_FLOW_STATE_WAIT_ANALYSIS = 0,
    G_FLOW_STATE_WAIT_WAVEFORM,
    G_FLOW_STATE_WAIT_RESTART
} GFlowState;

static int16_t s_CaptureFrame[SPECTRUM_FRAME_LENGTH];
static SpectrumResult s_Result;
static GMeasurementResult s_Measurement;
static GMeasurementWaveform s_Waveform;
static GFlowState s_State;
static uint32_t s_NextActionTick;
static uint32_t s_ReportSequence;
static uint32_t s_ActiveSequence;
static uint32_t s_CycleStartTick;
static uint32_t s_AnalysisElapsedMs;
static uint32_t s_FpgaId;
static uint8_t s_FpgaOnline;
static uint8_t s_WaveformCycles;

static void GSignalFlow_SendText(const char *text);
static void GSignalFlow_SendStartup(void);
static void GSignalFlow_SendError(const char *stage);
static void GSignalFlow_SendNoSignal(void);
static void GSignalFlow_SendResult(void);
static void GSignalFlow_SendMeasurement(void);
static void GSignalFlow_SendWaveform(uint32_t elapsed_ms);
static uint32_t GSignalFlow_RoundPositive(float value);
static void GSignalFlow_StartOrRetry(uint32_t now);
static void GSignalFlow_FinishCycle(uint32_t now);
static void GSignalFlow_HandleCommand(void);

void GSignalFlow_Init(void)
{
    memset(s_CaptureFrame, 0, sizeof(s_CaptureFrame));
    memset(&s_Result, 0, sizeof(s_Result));
    memset(&s_Measurement, 0, sizeof(s_Measurement));
    memset(&s_Waveform, 0, sizeof(s_Waveform));
    s_State = G_FLOW_STATE_WAIT_ANALYSIS;
    s_NextActionTick = HAL_GetTick();
    s_ReportSequence = 0UL;
    s_ActiveSequence = 0UL;
    s_CycleStartTick = HAL_GetTick();
    s_AnalysisElapsedMs = 0UL;
    s_FpgaId = 0UL;
    s_WaveformCycles = 1U;

    FpgaLink_Init();
    s_FpgaOnline = Fpga_ReadId(&s_FpgaId);
    GSignalFlow_SendStartup();

    if ((s_FpgaOnline != 0U) && (Fpga_StartCapture(0U) != 0U))
    {
        s_CycleStartTick = HAL_GetTick();
        s_NextActionTick = HAL_GetTick() + G_FLOW_STATUS_POLL_MS;
    }
    else
    {
        GSignalFlow_SendError("start");
        s_State = G_FLOW_STATE_WAIT_RESTART;
        s_NextActionTick = HAL_GetTick() + G_FLOW_RETRY_PERIOD_MS;
    }
}

void GSignalFlow_Process(void)
{
    uint32_t now = HAL_GetTick();

    GSignalFlow_HandleCommand();

    if ((int32_t)(now - s_NextActionTick) < 0)
    {
        return;
    }

    if (s_State == G_FLOW_STATE_WAIT_RESTART)
    {
        GSignalFlow_StartOrRetry(now);
        return;
    }

    {
        uint32_t status = 0UL;

        if (Fpga_ReadCaptureStatus(&status) == 0U)
        {
            GSignalFlow_SendError("status");
            s_State = G_FLOW_STATE_WAIT_RESTART;
            s_NextActionTick = now + G_FLOW_RETRY_PERIOD_MS;
            return;
        }

        if ((status & FPGA_CAPTURE_STATUS_DONE) == 0UL)
        {
            s_NextActionTick = now + G_FLOW_STATUS_POLL_MS;
            return;
        }

        if ((uint16_t)(status >> 16U) != FPGA_CAPTURE_FRAME_LENGTH)
        {
            GSignalFlow_SendError("length");
            s_State = G_FLOW_STATE_WAIT_RESTART;
            s_NextActionTick = now + G_FLOW_RETRY_PERIOD_MS;
            return;
        }
    }

    if (Fpga_ReadCaptureFrame(s_CaptureFrame, SPECTRUM_FRAME_LENGTH) == 0U)
    {
        GSignalFlow_SendError("frame");
        s_State = G_FLOW_STATE_WAIT_RESTART;
        s_NextActionTick = HAL_GetTick() + G_FLOW_RETRY_PERIOD_MS;
        return;
    }

    if (s_State == G_FLOW_STATE_WAIT_ANALYSIS)
    {
        if (SpectrumAnalyzer_Run(s_CaptureFrame, &s_Result) == 0U)
        {
            if (s_Result.status == SPECTRUM_STATUS_NO_SIGNAL)
            {
                s_ActiveSequence = s_ReportSequence;
                s_ReportSequence++;
                s_AnalysisElapsedMs = HAL_GetTick() - s_CycleStartTick;
                GSignalFlow_SendNoSignal();
            }
            else
            {
                GSignalFlow_SendError("spectrum");
            }
            GSignalFlow_FinishCycle(HAL_GetTick());
            return;
        }

        s_ActiveSequence = s_ReportSequence;
        s_ReportSequence++;
        s_AnalysisElapsedMs = HAL_GetTick() - s_CycleStartTick;
        GSignalFlow_SendResult();
        GSignalFlow_SendMeasurement();

        if (Fpga_StartCapture(1U) == 0U)
        {
            GSignalFlow_SendError("wave_start");
            GSignalFlow_FinishCycle(HAL_GetTick());
            return;
        }

        s_State = G_FLOW_STATE_WAIT_WAVEFORM;
        s_NextActionTick = HAL_GetTick() + G_FLOW_STATUS_POLL_MS;
        return;
    }

    if (GMeasurement_BuildWaveform(
            s_CaptureFrame,
            SPECTRUM_FRAME_LENGTH,
            G_MEASUREMENT_WAVEFORM_SAMPLE_RATE_HZ,
            s_Result.fundamental_hz,
            s_WaveformCycles,
            &s_Waveform) == 0U)
    {
        GSignalFlow_SendError("waveform");
    }
    else
    {
        GSignalFlow_SendWaveform(HAL_GetTick() - s_CycleStartTick);
    }

    GSignalFlow_FinishCycle(HAL_GetTick());
}

static void GSignalFlow_StartOrRetry(uint32_t now)
{
    if (s_FpgaOnline == 0U)
    {
        s_FpgaOnline = Fpga_ReadId(&s_FpgaId);
        if (s_FpgaOnline == 0U)
        {
            GSignalFlow_SendError("id");
            s_NextActionTick = now + G_FLOW_RETRY_PERIOD_MS;
            return;
        }
    }

    if (Fpga_StartCapture(0U) == 0U)
    {
        GSignalFlow_SendError("restart");
        s_NextActionTick = now + G_FLOW_RETRY_PERIOD_MS;
        return;
    }

    memset(&s_Result, 0, sizeof(s_Result));
    memset(&s_Measurement, 0, sizeof(s_Measurement));
    memset(&s_Waveform, 0, sizeof(s_Waveform));
    s_CycleStartTick = now;
    s_State = G_FLOW_STATE_WAIT_ANALYSIS;
    s_NextActionTick = now + G_FLOW_STATUS_POLL_MS;
}

static void GSignalFlow_FinishCycle(uint32_t now)
{
    s_State = G_FLOW_STATE_WAIT_RESTART;
    s_NextActionTick = now + G_FLOW_REPORT_PERIOD_MS;
}

static void GSignalFlow_HandleCommand(void)
{
    uint8_t command;

    if (GSerial_ReadByte(&command) == 0U)
    {
        return;
    }

    if ((command == (uint8_t)'1') || (command == (uint8_t)'3'))
    {
        char buffer[64];
        uint8_t cycles = (uint8_t)(command - (uint8_t)'0');

        (void)GSignalFlow_SetWaveformCycles(cycles);
        (void)snprintf(buffer,
                       sizeof(buffer),
                       "G_CMD,wave_cycles=%u,ok=1\r\n",
                       (unsigned int)cycles);
        GSignalFlow_SendText(buffer);
    }
}

static void GSignalFlow_SendText(const char *text)
{
    size_t length;

    if (text == NULL)
    {
        return;
    }

    length = strlen(text);
    if (length > 0xFFFFU)
    {
        length = 0xFFFFU;
    }

    (void)GSerial_Transmit((const uint8_t *)text,
                           (uint16_t)length,
                           G_FLOW_UART_TIMEOUT_MS);
}

static void GSignalFlow_SendStartup(void)
{
    char buffer[96];

    (void)snprintf(buffer,
                   sizeof(buffer),
                   "G_FLOW,boot,id=0x%08lX,online=%u,fs=1250000,n=4096\r\n",
                   (unsigned long)s_FpgaId,
                   (unsigned int)s_FpgaOnline);
    GSignalFlow_SendText(buffer);
}

static void GSignalFlow_SendError(const char *stage)
{
    char buffer[96];

    (void)snprintf(buffer,
                   sizeof(buffer),
                   "G_FLOW,error=%s,seq=%lu\r\n",
                   stage,
                   (unsigned long)s_ReportSequence);
    GSignalFlow_SendText(buffer);
}

static void GSignalFlow_SendNoSignal(void)
{
    char buffer[128];

    (void)snprintf(
        buffer,
        sizeof(buffer),
        "G_FLOW,no_signal,seq=%lu,t_ms=%lu,under2s=%u,threshold=%u\r\n",
        (unsigned long)s_ActiveSequence,
        (unsigned long)s_AnalysisElapsedMs,
        (unsigned int)((s_AnalysisElapsedMs <=
                        G_FLOW_RESPONSE_LIMIT_MS) ? 1U : 0U),
        (unsigned int)SPECTRUM_MIN_VALID_AMPLITUDE_CODES);
    GSignalFlow_SendText(buffer);
}

static void GSignalFlow_SendResult(void)
{
    char buffer[256];
    int written;
    uint8_t component;

    written = snprintf(buffer,
                       sizeof(buffer),
                       "G_FLOW,seq=%lu,f0=%luHz,n=%u,rms=%lu,vpp=%lu,t_ms=%lu,under2s=%u",
                       (unsigned long)s_ActiveSequence,
                       (unsigned long)GSignalFlow_RoundPositive(s_Result.fundamental_hz),
                       (unsigned int)s_Result.component_count,
                       (unsigned long)GSignalFlow_RoundPositive(s_Result.rms_codes),
                       (unsigned long)GSignalFlow_RoundPositive(s_Result.vpp_codes),
                       (unsigned long)s_AnalysisElapsedMs,
                       (unsigned int)((s_AnalysisElapsedMs <=
                                       G_FLOW_RESPONSE_LIMIT_MS) ? 1U : 0U));

    if (written < 0)
    {
        return;
    }

    for (component = 0U;
         (component < s_Result.component_count) &&
         ((size_t)written < sizeof(buffer));
         component++)
    {
        const SpectrumComponent *item = &s_Result.components[component];
        int appended = snprintf(&buffer[written],
                                sizeof(buffer) - (size_t)written,
                                ",h%u=%luHz:%lu",
                                (unsigned int)item->harmonic,
                                (unsigned long)GSignalFlow_RoundPositive(item->frequency_hz),
                                (unsigned long)GSignalFlow_RoundPositive(item->amplitude_codes));

        if (appended < 0)
        {
            break;
        }

        if ((size_t)appended >= sizeof(buffer) - (size_t)written)
        {
            written = (int)(sizeof(buffer) - 1U);
            break;
        }

        written += appended;
    }

    if ((size_t)written < sizeof(buffer))
    {
        int appended;

        if (s_Result.spur_valid != 0U)
        {
            appended = snprintf(&buffer[written],
                                sizeof(buffer) - (size_t)written,
                                ",spur=%luHz:%lu",
                                (unsigned long)GSignalFlow_RoundPositive(
                                    s_Result.spur_frequency_hz),
                                (unsigned long)GSignalFlow_RoundPositive(
                                    s_Result.spur_amplitude_codes));
        }
        else
        {
            appended = snprintf(&buffer[written],
                                sizeof(buffer) - (size_t)written,
                                ",spur=none");
        }

        if (appended >= 0)
        {
            if ((size_t)appended >=
                sizeof(buffer) - (size_t)written)
            {
                written = (int)(sizeof(buffer) - 1U);
            }
            else
            {
                written += appended;
            }
        }
    }

    if ((size_t)written + 2U < sizeof(buffer))
    {
        buffer[written++] = '\r';
        buffer[written++] = '\n';
        buffer[written] = '\0';
    }
    else
    {
        buffer[sizeof(buffer) - 3U] = '\r';
        buffer[sizeof(buffer) - 2U] = '\n';
        buffer[sizeof(buffer) - 1U] = '\0';
    }

    GSignalFlow_SendText(buffer);
}

static void GSignalFlow_SendMeasurement(void)
{
    char buffer[256];
    int written;
    uint8_t component;

    if (GMeasurement_Convert(&s_Result,
                             GMeasurementCalibration_Get(),
                             &s_Measurement) == 0U)
    {
        (void)snprintf(buffer,
                       sizeof(buffer),
                       "G_MEAS,seq=%lu,cal=0,reason=no_mv_table\r\n",
                       (unsigned long)s_ActiveSequence);
        GSignalFlow_SendText(buffer);
        return;
    }

    written = snprintf(
        buffer,
        sizeof(buffer),
        "G_MEAS,seq=%lu,cal=1,f0=%luHz,upp=%lumV,urms=%lumV,n=%u",
        (unsigned long)s_ActiveSequence,
        (unsigned long)GSignalFlow_RoundPositive(
            s_Measurement.fundamental_hz),
        (unsigned long)GSignalFlow_RoundPositive(s_Measurement.upp_mv),
        (unsigned long)GSignalFlow_RoundPositive(s_Measurement.urms_mv),
        (unsigned int)s_Measurement.component_count);

    if (written < 0)
    {
        return;
    }

    for (component = 0U;
         (component < s_Measurement.component_count) &&
         ((size_t)written < sizeof(buffer));
         component++)
    {
        const GMeasurementComponent *item =
            &s_Measurement.components[component];
        int appended = snprintf(
            &buffer[written],
            sizeof(buffer) - (size_t)written,
            ",h%u=%luHz:%lumV",
            (unsigned int)item->harmonic,
            (unsigned long)GSignalFlow_RoundPositive(item->frequency_hz),
            (unsigned long)GSignalFlow_RoundPositive(item->amplitude_mv));

        if (appended < 0)
        {
            break;
        }
        if ((size_t)appended >= sizeof(buffer) - (size_t)written)
        {
            written = (int)(sizeof(buffer) - 1U);
            break;
        }
        written += appended;
    }

    if ((size_t)written + 2U < sizeof(buffer))
    {
        buffer[written++] = '\r';
        buffer[written++] = '\n';
        buffer[written] = '\0';
    }
    else
    {
        buffer[sizeof(buffer) - 3U] = '\r';
        buffer[sizeof(buffer) - 2U] = '\n';
        buffer[sizeof(buffer) - 1U] = '\0';
    }

    GSignalFlow_SendText(buffer);
}

static void GSignalFlow_SendWaveform(uint32_t elapsed_ms)
{
    char buffer[256];
    uint16_t offset;

    if ((s_ActiveSequence % G_FLOW_WAVE_REPORT_DIVIDER) != 0UL)
    {
        return;
    }

    (void)snprintf(
        buffer,
        sizeof(buffer),
        "G_WAVE,seq=%lu,cycles=%u,n=%u,fs=5000000,start=%lu,span=%lu,min=%d,max=%d,t_ms=%lu,under2s=%u\r\n",
        (unsigned long)s_ActiveSequence,
        (unsigned int)s_Waveform.cycles,
        (unsigned int)s_Waveform.point_count,
        (unsigned long)GSignalFlow_RoundPositive(s_Waveform.start_sample),
        (unsigned long)GSignalFlow_RoundPositive(s_Waveform.span_samples),
        (int)s_Waveform.minimum_code,
        (int)s_Waveform.maximum_code,
        (unsigned long)elapsed_ms,
        (unsigned int)((elapsed_ms <= G_FLOW_RESPONSE_LIMIT_MS) ? 1U : 0U));
    GSignalFlow_SendText(buffer);

    for (offset = 0U;
         offset < s_Waveform.point_count;
         offset = (uint16_t)(offset + G_FLOW_WAVE_DATA_PER_LINE))
    {
        int written = snprintf(
            buffer,
            sizeof(buffer),
            "G_WAVE_DATA,seq=%lu,off=%u",
            (unsigned long)s_ActiveSequence,
            (unsigned int)offset);
        uint16_t index;

        if (written < 0)
        {
            return;
        }

        for (index = offset;
             (index < s_Waveform.point_count) &&
             (index < offset + G_FLOW_WAVE_DATA_PER_LINE);
             index++)
        {
            int appended = snprintf(
                &buffer[written],
                sizeof(buffer) - (size_t)written,
                ",%d",
                (int)s_Waveform.points[index]);

            if ((appended < 0) ||
                ((size_t)appended >=
                 sizeof(buffer) - (size_t)written))
            {
                return;
            }
            written += appended;
        }

        if ((size_t)written + 2U >= sizeof(buffer))
        {
            return;
        }
        buffer[written++] = '\r';
        buffer[written++] = '\n';
        buffer[written] = '\0';
        GSignalFlow_SendText(buffer);
    }
}

static uint32_t GSignalFlow_RoundPositive(float value)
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

uint8_t GSignalFlow_SetWaveformCycles(uint8_t cycles)
{
    if ((cycles != 1U) && (cycles != 3U))
    {
        return 0U;
    }

    s_WaveformCycles = cycles;
    return 1U;
}

const GMeasurementResult *GSignalFlow_GetLatestMeasurement(void)
{
    return &s_Measurement;
}

const GMeasurementWaveform *GSignalFlow_GetLatestWaveform(void)
{
    return &s_Waveform;
}
