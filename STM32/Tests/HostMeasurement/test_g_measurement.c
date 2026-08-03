#include "GMeasurement.h"
#include "GMeasurementCalibration.h"
#include "GMeasurementPhaseCalibration.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_PI 3.14159265358979323846
#define TEST_FRAME_LENGTH 4096U

static int16_t s_FrameA[TEST_FRAME_LENGTH];
static int16_t s_FrameB[TEST_FRAME_LENGTH];

static int NearlyEqual(double actual, double expected, double tolerance)
{
    return fabs(actual - expected) <= tolerance;
}

static int AddSystemPhase(SpectrumResult *spectrum)
{
    uint8_t component;

    for (component = 0U;
         component < spectrum->component_count;
         component++)
    {
        float system_phase;

        if (GMeasurementPhaseCalibration_GetPhaseRad(
                spectrum->components[component].frequency_hz,
                &system_phase) == 0U)
        {
            return 0;
        }
        spectrum->components[component].phase_rad += system_phase;
    }
    return 1;
}

static double ReconstructExpectedUpp(const SpectrumResult *spectrum,
                                     double mv_per_code)
{
    double minimum = 0.0;
    double maximum = 0.0;
    unsigned int point;
    uint8_t component;

    for (point = 0U; point < 65536U; point++)
    {
        double phase = 2.0 * TEST_PI * (double)point / 65536.0;
        double value = 0.0;

        for (component = 0U;
             component < spectrum->component_count;
             component++)
        {
            const SpectrumComponent *item =
                &spectrum->components[component];

            value += (double)item->amplitude_codes * mv_per_code *
                     cos((double)item->harmonic * phase +
                         (double)item->phase_rad);
        }

        if (point == 0U)
        {
            minimum = value;
            maximum = value;
        }
        else
        {
            if (value < minimum)
            {
                minimum = value;
            }
            if (value > maximum)
            {
                maximum = value;
            }
        }
    }

    return maximum - minimum;
}

static int TestMeasurementConversion(void)
{
    static const GMeasurementCalibrationPoint calibration_points[] =
    {
        {  10000.0f, 0.0100f },
        { 500000.0f, 0.0200f }
    };
    static const GMeasurementCalibration calibration =
    {
        calibration_points,
        2U
    };
    SpectrumResult spectrum;
    SpectrumResult expected_spectrum;
    GMeasurementResult measurement;
    double expected_rms;
    double expected_upp;

    memset(&spectrum, 0, sizeof(spectrum));
    spectrum.valid = 1U;
    spectrum.fundamental_hz = 100000.0f;
    spectrum.component_count = 3U;
    spectrum.components[0].harmonic = 1U;
    spectrum.components[0].frequency_hz = 100000.0f;
    spectrum.components[0].amplitude_codes = 1000.0f;
    spectrum.components[0].phase_rad = 0.2f;
    spectrum.components[1].harmonic = 3U;
    spectrum.components[1].frequency_hz = 300000.0f;
    spectrum.components[1].amplitude_codes = 400.0f;
    spectrum.components[1].phase_rad = -0.7f;
    spectrum.components[2].harmonic = 4U;
    spectrum.components[2].frequency_hz = 400000.0f;
    spectrum.components[2].amplitude_codes = 200.0f;
    spectrum.components[2].phase_rad = 1.1f;
    expected_spectrum = spectrum;
    if (!AddSystemPhase(&spectrum))
    {
        printf("FAIL conversion system phase setup\n");
        return 0;
    }

    if (GMeasurement_Convert(&spectrum,
                             &calibration,
                             &measurement) == 0U)
    {
        printf("FAIL conversion returned invalid\n");
        return 0;
    }

    /*
     * 100 kHz 插值得 0.0118367347 mV/code；
     * 300 kHz 插值得 0.0159183673；400 kHz 插值得 0.0179591837。
     */
    if (!NearlyEqual(measurement.components[0].amplitude_mv,
                     11.8367347,
                     0.002) ||
        !NearlyEqual(measurement.components[1].amplitude_mv,
                     6.3673469,
                     0.002) ||
        !NearlyEqual(measurement.components[2].amplitude_mv,
                     3.5918367,
                     0.002))
    {
        printf("FAIL conversion interpolation %.5f %.5f %.5f\n",
               (double)measurement.components[0].amplitude_mv,
               (double)measurement.components[1].amplitude_mv,
               (double)measurement.components[2].amplitude_mv);
        return 0;
    }

    expected_rms =
        sqrt((11.8367347 * 11.8367347 +
              6.3673469 * 6.3673469 +
              3.5918367 * 3.5918367) / 2.0);
    if (!NearlyEqual(measurement.urms_mv, expected_rms, 0.003))
    {
        printf("FAIL conversion rms actual=%.6f expected=%.6f\n",
               (double)measurement.urms_mv,
               expected_rms);
        return 0;
    }

    /*
     * 构造一个等比例标定结果，只用来独立核对相位重建 Upp。
     */
    {
        static const GMeasurementCalibrationPoint flat_point =
        {
            10000.0f,
            0.01f
        };
        static const GMeasurementCalibration flat_calibration =
        {
            &flat_point,
            1U
        };

        if (GMeasurement_Convert(&spectrum,
                                 &flat_calibration,
                                 &measurement) == 0U)
        {
            printf("FAIL flat conversion returned invalid\n");
            return 0;
        }
        expected_upp =
            ReconstructExpectedUpp(&expected_spectrum, 0.01);
        if (!NearlyEqual(measurement.upp_mv, expected_upp, 0.02))
        {
            printf("FAIL conversion upp actual=%.6f expected=%.6f\n",
                   (double)measurement.upp_mv,
                   expected_upp);
            return 0;
        }
    }

    printf("PASS calibrated measurement conversion\n");
    return 1;
}

static int TestPhaseCalibration(void)
{
    float phase_rad;

    if ((GMeasurementPhaseCalibration_GetPhaseRad(
             20000.0f,
             &phase_rad) == 0U) ||
        !NearlyEqual(phase_rad, -0.139834046, 2.0e-6) ||
        (GMeasurementPhaseCalibration_GetPhaseRad(
             452500.0f,
             &phase_rad) == 0U) ||
        !NearlyEqual(phase_rad, -4.143645995, 2.0e-6) ||
        (GMeasurementPhaseCalibration_GetPhaseRad(
             -1.0f,
             &phase_rad) != 0U) ||
        (GMeasurementPhaseCalibration_GetPhaseRad(
             505001.0f,
             &phase_rad) != 0U) ||
        (GMeasurementPhaseCalibration_GetPhaseRad(
             100000.0f,
             NULL) != 0U))
    {
        printf("FAIL phase calibration lookup\n");
        return 0;
    }

    printf("PASS phase calibration grid/interpolation/bounds\n");
    return 1;
}

static int RunCompetitionUppCase(const char *name,
                                 float fundamental_hz,
                                 const uint8_t harmonics[3],
                                 const float amplitudes_mv[3],
                                 const float sine_phases_deg[3],
                                 float frame_phase,
                                 double expected_upp,
                                 double expected_urms)
{
    static const GMeasurementCalibrationPoint flat_point =
    {
        10000.0f,
        1.0f
    };
    static const GMeasurementCalibration flat_calibration =
    {
        &flat_point,
        1U
    };
    SpectrumResult spectrum;
    GMeasurementResult measurement;
    uint8_t component;

    memset(&spectrum, 0, sizeof(spectrum));
    spectrum.valid = 1U;
    spectrum.fundamental_hz = fundamental_hz;
    spectrum.component_count = 3U;

    for (component = 0U; component < 3U; component++)
    {
        float system_phase;
        float input_phase =
            sine_phases_deg[component] *
            (float)(TEST_PI / 180.0) -
            (float)(0.5 * TEST_PI);

        spectrum.components[component].harmonic = harmonics[component];
        spectrum.components[component].frequency_hz =
            fundamental_hz * (float)harmonics[component];
        spectrum.components[component].amplitude_codes =
            amplitudes_mv[component];
        if (GMeasurementPhaseCalibration_GetPhaseRad(
                spectrum.components[component].frequency_hz,
                &system_phase) == 0U)
        {
            printf("FAIL %-18s phase setup\n", name);
            return 0;
        }
        spectrum.components[component].phase_rad =
            input_phase +
            system_phase +
            (float)harmonics[component] * frame_phase;
    }

    if (GMeasurement_Convert(&spectrum,
                             &flat_calibration,
                             &measurement) == 0U)
    {
        printf("FAIL %-18s conversion\n", name);
        return 0;
    }

    if (!NearlyEqual(measurement.upp_mv, expected_upp, 0.03) ||
        !NearlyEqual(measurement.urms_mv, expected_urms, 0.01))
    {
        printf("FAIL %-18s upp=%.6f rms=%.6f\n",
               name,
               (double)measurement.upp_mv,
               (double)measurement.urms_mv);
        return 0;
    }

    for (component = 0U; component < 3U; component++)
    {
        if (!NearlyEqual(measurement.components[component].phase_rad,
                         spectrum.components[component].phase_rad,
                         1.0e-6))
        {
            printf("FAIL %-18s raw phase overwritten\n", name);
            return 0;
        }
    }

    printf("PASS %-18s upp=%.3f rms=%.3f\n",
           name,
           (double)measurement.upp_mv,
           (double)measurement.urms_mv);
    return 1;
}

static int TestCompetitionUppPhaseCompensation(void)
{
    static const uint8_t ua_harmonics[3] = { 1U, 3U, 7U };
    static const float ua_amplitudes[3] = { 45.0f, 30.0f, 20.0f };
    static const float zero_phases[3] = { 0.0f, 0.0f, 0.0f };
    static const uint8_t ub_harmonics[3] = { 1U, 4U, 9U };
    static const float ub_amplitudes[3] = { 40.0f, 25.0f, 15.0f };
    static const float ub_relative_phases[3] =
        { 0.0f, 100.0f, 210.0f };
    int passed = 1;

    passed &= RunCompetitionUppCase("ua-zero",
                                    20000.0f,
                                    ua_harmonics,
                                    ua_amplitudes,
                                    zero_phases,
                                    0.0f,
                                    112.590324,
                                    40.773766);
    passed &= RunCompetitionUppCase("ua-time-shift",
                                    20000.0f,
                                    ua_harmonics,
                                    ua_amplitudes,
                                    zero_phases,
                                    0.37f,
                                    112.590324,
                                    40.773766);
    passed &= RunCompetitionUppCase("ub-zero",
                                    50000.0f,
                                    ub_harmonics,
                                    ub_amplitudes,
                                    zero_phases,
                                    0.0f,
                                    118.899392,
                                    35.0);
    passed &= RunCompetitionUppCase("ub-relative",
                                    50000.0f,
                                    ub_harmonics,
                                    ub_amplitudes,
                                    ub_relative_phases,
                                    0.0f,
                                    119.001405,
                                    35.0);
    return passed;
}

static int TestPhaseCompensationFallback(void)
{
    static const GMeasurementCalibrationPoint flat_point =
    {
        10000.0f,
        1.0f
    };
    static const GMeasurementCalibration flat_calibration =
    {
        &flat_point,
        1U
    };
    SpectrumResult spectrum;
    GMeasurementResult measurement;
    double expected_upp;

    memset(&spectrum, 0, sizeof(spectrum));
    spectrum.valid = 1U;
    spectrum.fundamental_hz = 100000.0f;
    spectrum.component_count = 2U;
    spectrum.components[0].harmonic = 1U;
    spectrum.components[0].frequency_hz = 100000.0f;
    spectrum.components[0].amplitude_codes = 40.0f;
    spectrum.components[0].phase_rad = 0.2f;
    spectrum.components[1].harmonic = 5U;
    spectrum.components[1].frequency_hz = 506000.0f;
    spectrum.components[1].amplitude_codes = 20.0f;
    spectrum.components[1].phase_rad = -0.7f;
    expected_upp = ReconstructExpectedUpp(&spectrum, 1.0);

    if ((GMeasurement_Convert(&spectrum,
                              &flat_calibration,
                              &measurement) == 0U) ||
        !NearlyEqual(measurement.upp_mv, expected_upp, 0.03))
    {
        printf("FAIL phase compensation frame fallback\n");
        return 0;
    }

    printf("PASS phase compensation frame fallback\n");
    return 1;
}

static int TestMissingCalibration(void)
{
    SpectrumResult spectrum;
    GMeasurementResult measurement;
    GMeasurementCalibration calibration = { NULL, 0U };

    memset(&spectrum, 0, sizeof(spectrum));
    memset(&measurement, 0xA5, sizeof(measurement));
    spectrum.valid = 1U;
    spectrum.component_count = 1U;
    spectrum.components[0].harmonic = 1U;
    spectrum.components[0].frequency_hz = 100000.0f;
    spectrum.components[0].amplitude_codes = 1000.0f;

    if ((GMeasurement_Convert(&spectrum,
                              &calibration,
                              &measurement) != 0U) ||
        (measurement.valid != 0U))
    {
        printf("FAIL missing calibration accepted\n");
        return 0;
    }

    printf("PASS missing calibration rejected\n");
    return 1;
}

static int TestProductionCalibration(void)
{
    static const GMeasurementCalibrationPoint high_z_points[] =
    {
        {  10000.0f, 0.035275259f },
        {  50000.0f, 0.035068414f },
        { 100000.0f, 0.034883149f },
        { 200000.0f, 0.035057586f },
        { 300000.0f, 0.035663438f },
        { 400000.0f, 0.035773331f },
        { 500000.0f, 0.036831843f }
    };
    static const GMeasurementCalibration high_z_calibration =
    {
        high_z_points,
        (uint8_t)(sizeof(high_z_points) / sizeof(high_z_points[0]))
    };
    const double source_scale = 0.5;
    const GMeasurementCalibration *calibration;
    SpectrumResult spectrum;
    GMeasurementResult measurement;
    GMeasurementResult high_z_measurement;
    uint8_t index;
    double expected_scale_150k =
        source_scale * 0.5 *
        ((double)high_z_points[2].mv_per_code +
         (double)high_z_points[3].mv_per_code);

    if (GMeasurementCalibration_Select(
            G_MEASUREMENT_CALIBRATION_PROFILE_A) == 0U)
    {
        printf("FAIL select production calibration A\n");
        return 0;
    }
    calibration = GMeasurementCalibration_Get();

    if ((calibration == NULL) ||
        (calibration->points == NULL) ||
        (calibration->point_count != 7U))
    {
        printf("FAIL production calibration point count\n");
        return 0;
    }

    for (index = 0U; index < calibration->point_count; index++)
    {
        if (!NearlyEqual(calibration->points[index].frequency_hz,
                         high_z_points[index].frequency_hz,
                         0.01) ||
            !NearlyEqual(calibration->points[index].mv_per_code,
                         (double)high_z_points[index].mv_per_code *
                         source_scale,
                         1.0e-8))
        {
            printf("FAIL production 50-ohm calibration point %u\n",
                   (unsigned int)index);
            return 0;
        }
    }

    memset(&spectrum, 0, sizeof(spectrum));
    spectrum.valid = 1U;
    spectrum.component_count = 1U;
    spectrum.components[0].harmonic = 1U;
    spectrum.components[0].frequency_hz = 150000.0f;
    spectrum.components[0].amplitude_codes = 1000.0f;
    spectrum.components[0].phase_rad = 0.2f;
    spectrum.component_count = 3U;
    spectrum.components[1].harmonic = 3U;
    spectrum.components[1].frequency_hz = 300000.0f;
    spectrum.components[1].amplitude_codes = 400.0f;
    spectrum.components[1].phase_rad = -0.7f;
    spectrum.components[2].harmonic = 4U;
    spectrum.components[2].frequency_hz = 450000.0f;
    spectrum.components[2].amplitude_codes = 200.0f;
    spectrum.components[2].phase_rad = 1.1f;
    spectrum.spur_valid = 1U;
    spectrum.spur_frequency_hz = 250000.0f;
    spectrum.spur_amplitude_codes = 300.0f;

    if ((GMeasurement_Convert(&spectrum,
                              calibration,
                              &measurement) == 0U) ||
        !NearlyEqual(measurement.components[0].amplitude_mv,
                     1000.0 * expected_scale_150k,
                     0.002))
    {
        printf("FAIL production calibration interpolation\n");
        return 0;
    }

    if (GMeasurement_Convert(&spectrum,
                             &high_z_calibration,
                             &high_z_measurement) == 0U)
    {
        printf("FAIL High-Z reference conversion\n");
        return 0;
    }

    for (index = 0U; index < spectrum.component_count; index++)
    {
        if (!NearlyEqual(measurement.components[index].amplitude_mv,
                         (double)high_z_measurement.components[index].
                         amplitude_mv * source_scale,
                         0.002))
        {
            printf("FAIL production component scale %u\n",
                   (unsigned int)index);
            return 0;
        }
    }

    if (!NearlyEqual(measurement.upp_mv,
                     (double)high_z_measurement.upp_mv * source_scale,
                     0.002) ||
        !NearlyEqual(measurement.urms_mv,
                     (double)high_z_measurement.urms_mv * source_scale,
                     0.002) ||
        !NearlyEqual(measurement.spur_amplitude_mv,
                     (double)high_z_measurement.spur_amplitude_mv *
                     source_scale,
                     0.002))
    {
        printf("FAIL production aggregate 50-ohm scale\n");
        return 0;
    }

    printf("PASS production 7-point 50-ohm scale and interpolation\n");
    return 1;
}

static int TestCalibrationProfiles(void)
{
    static const GMeasurementCalibrationPoint expected_b_points[] =
    {
        {  10000.0f, 0.034647713f * 0.5f },
        {  20000.0f, 0.034654692f * 0.5f },
        {  30000.0f, 0.034731901f * 0.5f },
        {  40000.0f, 0.034697971f * 0.5f },
        {  50000.0f, 0.034672383f * 0.5f },
        { 100000.0f, 0.034514723f * 0.5f },
        { 110000.0f, 0.034182177f * 0.5f },
        { 120000.0f, 0.034199450f * 0.5f },
        { 130000.0f, 0.034220091f * 0.5f },
        { 140000.0f, 0.034260558f * 0.5f },
        { 150000.0f, 0.034286560f * 0.5f },
        { 160000.0f, 0.034361432f * 0.5f },
        { 170000.0f, 0.034409935f * 0.5f },
        { 180000.0f, 0.034484556f * 0.5f },
        { 190000.0f, 0.034580238f * 0.5f },
        { 200000.0f, 0.034668344f * 0.5f },
        { 250000.0f, 0.035064135f * 0.5f },
        { 300000.0f, 0.035262632f * 0.5f },
        { 350000.0f, 0.035258807f * 0.5f },
        { 360000.0f, 0.035265235f * 0.5f },
        { 370000.0f, 0.035269975f * 0.5f },
        { 380000.0f, 0.035309910f * 0.5f },
        { 390000.0f, 0.035363542f * 0.5f },
        { 400000.0f, 0.035472616f * 0.5f },
        { 450000.0f, 0.036142710f * 0.5f },
        { 460000.0f, 0.036145258f * 0.5f },
        { 470000.0f, 0.036085584f * 0.5f },
        { 480000.0f, 0.035984983f * 0.5f },
        { 490000.0f, 0.036026919f * 0.5f },
        { 500000.0f, 0.036467973f * 0.5f }
    };
    const GMeasurementCalibration *calibration_a;
    const GMeasurementCalibration *calibration_b;
    GMeasurementCalibrationLookup lookup;
    uint8_t index;

    if ((GMeasurementCalibration_Select(
             G_MEASUREMENT_CALIBRATION_PROFILE_A) == 0U) ||
        (GMeasurementCalibration_GetActiveProfile() !=
         G_MEASUREMENT_CALIBRATION_PROFILE_A))
    {
        printf("FAIL select calibration profile A\n");
        return 0;
    }
    calibration_a = GMeasurementCalibration_Get();

    if ((GMeasurementCalibration_Select(
             G_MEASUREMENT_CALIBRATION_PROFILE_B) == 0U) ||
        (GMeasurementCalibration_GetActiveProfile() !=
         G_MEASUREMENT_CALIBRATION_PROFILE_B))
    {
        printf("FAIL select calibration profile B\n");
        return 0;
    }
    calibration_b = GMeasurementCalibration_Get();

    if ((calibration_a == NULL) ||
        (calibration_b == NULL) ||
        (calibration_a == calibration_b) ||
        (calibration_a->points == calibration_b->points) ||
        (calibration_a->point_count != 7U) ||
        (calibration_b->point_count !=
         (uint8_t)(sizeof(expected_b_points) /
                   sizeof(expected_b_points[0]))))
    {
        printf("FAIL independent calibration profile tables\n");
        return 0;
    }

    for (index = 0U; index < calibration_b->point_count; index++)
    {
        if (!NearlyEqual(calibration_b->points[index].frequency_hz,
                         expected_b_points[index].frequency_hz,
                         0.01) ||
            !NearlyEqual(calibration_b->points[index].mv_per_code,
                         expected_b_points[index].mv_per_code,
                         1.0e-8))
        {
            printf("FAIL calibration profile B point %u\n",
                   (unsigned int)index);
            return 0;
        }
    }

    if ((GMeasurement_GetCalibrationLookup(calibration_b,
                                            155000.0f,
                                            &lookup) == 0U) ||
        (lookup.left_index != 10U) ||
        (lookup.right_index != 11U) ||
        !NearlyEqual(lookup.ratio, 0.5, 1.0e-6) ||
        !NearlyEqual(
            lookup.mv_per_code,
            0.5 * ((double)expected_b_points[10].mv_per_code +
                   (double)expected_b_points[11].mv_per_code),
            1.0e-8))
    {
        printf("FAIL calibration lookup diagnostics\n");
        return 0;
    }

    if ((GMeasurementCalibration_Select(
             (GMeasurementCalibrationProfile)2) != 0U) ||
        (GMeasurementCalibration_GetActiveProfile() !=
         G_MEASUREMENT_CALIBRATION_PROFILE_B) ||
        (GMeasurementCalibration_Get() != calibration_b))
    {
        printf("FAIL invalid calibration profile handling\n");
        return 0;
    }

    if ((GMeasurementCalibration_Select(
             G_MEASUREMENT_CALIBRATION_PROFILE_A) == 0U) ||
        (GMeasurementCalibration_Get() != calibration_a))
    {
        printf("FAIL switch calibration profile back to A\n");
        return 0;
    }

    printf("PASS independent 7/30-point profiles and lookup diagnostics\n");
    return 1;
}

static void GenerateWaveform(int16_t *frame, double phase_offset)
{
    unsigned int index;
    const double f0 = 10500.0;
    const double fs = 5000000.0;

    for (index = 0U; index < TEST_FRAME_LENGTH; index++)
    {
        double theta =
            2.0 * TEST_PI * f0 * (double)index / fs + phase_offset;
        double value =
            700.0 +
            3500.0 * cos(theta) +
            7000.0 * cos(3.0 * theta - 0.7) +
            2400.0 * cos(4.0 * theta + 1.1);

        frame[index] =
            (int16_t)((value >= 0.0) ? (value + 0.5) : (value - 0.5));
    }
}

static void GenerateSineWaveform(int16_t *frame, double phase_offset)
{
    unsigned int index;
    const double f0 = 10500.0;
    const double fs = 5000000.0;

    for (index = 0U; index < TEST_FRAME_LENGTH; index++)
    {
        double theta =
            2.0 * TEST_PI * f0 * (double)index / fs + phase_offset;
        double value = 700.0 + 10000.0 * cos(theta);

        frame[index] =
            (int16_t)((value >= 0.0) ? (value + 0.5) : (value - 0.5));
    }
}

static int TestWaveformCycles(void)
{
    GMeasurementWaveform one_a;
    GMeasurementWaveform one_b;
    GMeasurementWaveform sine;
    GMeasurementWaveform three;
    double normalized_error = 0.0;
    double range;
    double sine_midpoint;
    double sine_tolerance;
    uint16_t index;

    GenerateWaveform(s_FrameA, 0.37);
    GenerateWaveform(s_FrameB, 1.61);

    if ((GMeasurement_BuildWaveform(s_FrameA,
                                    TEST_FRAME_LENGTH,
                                    5000000.0f,
                                    10500.0f,
                                    1U,
                                    &one_a) == 0U) ||
        (GMeasurement_BuildWaveform(s_FrameB,
                                    TEST_FRAME_LENGTH,
                                    5000000.0f,
                                    10500.0f,
                                    1U,
                                    &one_b) == 0U) ||
        (GMeasurement_BuildWaveform(s_FrameA,
                                    TEST_FRAME_LENGTH,
                                    5000000.0f,
                                    10500.0f,
                                    3U,
                                    &three) == 0U))
    {
        printf("FAIL waveform builder returned invalid\n");
        return 0;
    }

    GenerateSineWaveform(s_FrameA, 0.83);
    if (GMeasurement_BuildWaveform(s_FrameA,
                                   TEST_FRAME_LENGTH,
                                   5000000.0f,
                                   10500.0f,
                                   1U,
                                   &sine) == 0U)
    {
        printf("FAIL sine waveform builder returned invalid\n");
        return 0;
    }

    if ((one_a.cycles != 1U) ||
        (three.cycles != 3U) ||
        !NearlyEqual(one_a.span_samples,
                     5000000.0 / 10500.0,
                     0.05) ||
        !NearlyEqual(three.span_samples,
                     3.0 * 5000000.0 / 10500.0,
                     0.15))
    {
        printf("FAIL waveform span one=%.3f three=%.3f\n",
               (double)one_a.span_samples,
               (double)three.span_samples);
        return 0;
    }

    range = (double)one_a.maximum_code - (double)one_a.minimum_code;
    for (index = 0U; index < G_MEASUREMENT_WAVEFORM_POINTS; index++)
    {
        normalized_error +=
            fabs((double)one_a.points[index] -
                 (double)one_b.points[index]) /
            range;
    }
    normalized_error /= (double)G_MEASUREMENT_WAVEFORM_POINTS;

    sine_midpoint =
        0.5 * ((double)sine.maximum_code +
               (double)sine.minimum_code);
    sine_tolerance =
        0.03 * ((double)sine.maximum_code -
                (double)sine.minimum_code);

    if ((normalized_error > 0.03) ||
        (fabs((double)sine.points[0] - sine_midpoint) >
         sine_tolerance) ||
        (fabs((double)sine.points[
                  G_MEASUREMENT_WAVEFORM_POINTS - 1U] -
              sine_midpoint) >
         sine_tolerance) ||
        !(sine.points[1] > sine.points[0]))
    {
        printf("FAIL waveform alignment error=%.5f "
               "sine=%d/%d/%d midpoint=%.1f tolerance=%.1f\n",
               normalized_error,
               (int)sine.points[0],
               (int)sine.points[1],
               (int)sine.points[
                   G_MEASUREMENT_WAVEFORM_POINTS - 1U],
               sine_midpoint,
               sine_tolerance);
        return 0;
    }

    printf("PASS 1/3-cycle rising-zero alignment error=%.5f\n",
           normalized_error);
    return 1;
}

static double TestCalibrationScale(double frequency_hz)
{
    const double scale_100k = 0.010000;
    const double scale_500k = 0.010563;

    if (frequency_hz <= 100000.0)
    {
        return scale_100k;
    }
    if (frequency_hz >= 500000.0)
    {
        return scale_500k;
    }

    return scale_100k +
           (frequency_hz - 100000.0) /
           400000.0 *
           (scale_500k - scale_100k);
}

static double ExpectedPhysicalUpp(void)
{
    double minimum = 0.0;
    double maximum = 0.0;
    unsigned int point;

    for (point = 0U; point < 65536U; point++)
    {
        double theta = 2.0 * TEST_PI * (double)point / 65536.0;
        double value =
            80.0 * cos(theta + 0.2) +
            30.0 * cos(5.0 * theta - 0.7);

        if (point == 0U)
        {
            minimum = value;
            maximum = value;
        }
        else
        {
            if (value < minimum)
            {
                minimum = value;
            }
            if (value > maximum)
            {
                maximum = value;
            }
        }
    }

    return maximum - minimum;
}

static int TestEndToEndMvLimits(void)
{
    static const GMeasurementCalibrationPoint calibration_points[] =
    {
        { 100000.0f, 0.010000f },
        { 500000.0f, 0.010563f }
    };
    static const GMeasurementCalibration calibration =
    {
        calibration_points,
        2U
    };
    SpectrumResult spectrum;
    GMeasurementResult measurement;
    double expected_rms = sqrt((80.0 * 80.0 + 30.0 * 30.0) / 2.0);
    double expected_upp = ExpectedPhysicalUpp();
    float fundamental_system_phase;
    float harmonic_system_phase;
    unsigned int index;

    if ((GMeasurementPhaseCalibration_GetPhaseRad(
             100000.0f,
             &fundamental_system_phase) == 0U) ||
        (GMeasurementPhaseCalibration_GetPhaseRad(
             500000.0f,
             &harmonic_system_phase) == 0U))
    {
        printf("FAIL end-to-end phase setup\n");
        return 0;
    }

    for (index = 0U; index < TEST_FRAME_LENGTH; index++)
    {
        double time = (double)index / (double)SPECTRUM_SAMPLE_RATE_HZ;
        double fundamental_codes =
            80.0 / TestCalibrationScale(100000.0);
        double harmonic_codes =
            30.0 / TestCalibrationScale(500000.0);
        double value =
            700.0 +
            fundamental_codes *
                cos(2.0 * TEST_PI * 100000.0 * time +
                    0.2 + (double)fundamental_system_phase) +
            harmonic_codes *
                cos(2.0 * TEST_PI * 500000.0 * time -
                    0.7 + (double)harmonic_system_phase);

        s_FrameA[index] =
            (int16_t)((value >= 0.0) ? (value + 0.5) : (value - 0.5));
    }

    if ((SpectrumAnalyzer_Run(s_FrameA, &spectrum) == 0U) ||
        (GMeasurement_Convert(&spectrum,
                              &calibration,
                              &measurement) == 0U))
    {
        printf("FAIL end-to-end pipeline returned invalid\n");
        return 0;
    }

    if ((spectrum.component_count != 2U) ||
        (spectrum.components[0].harmonic != 1U) ||
        (spectrum.components[1].harmonic != 5U) ||
        (fabs((double)spectrum.fundamental_hz - 100000.0) > 1000.0) ||
        (fabs((double)measurement.components[0].amplitude_mv - 80.0) >
         5.0) ||
        (fabs((double)measurement.components[1].amplitude_mv - 30.0) >
         5.0) ||
        (fabs((double)measurement.urms_mv - expected_rms) > 5.0) ||
        (fabs((double)measurement.upp_mv - expected_upp) > 5.0))
    {
        printf("FAIL end-to-end f0=%.2f h1=%.3f h5=%.3f rms=%.3f upp=%.3f\n",
               (double)spectrum.fundamental_hz,
               (double)measurement.components[0].amplitude_mv,
               (double)measurement.components[1].amplitude_mv,
               (double)measurement.urms_mv,
               (double)measurement.upp_mv);
        return 0;
    }

    printf("PASS end-to-end absolute limits f0err=%.2fHz "
           "h1err=%.3fmV h5err=%.3fmV rmserr=%.3fmV upperr=%.3fmV\n",
           fabs((double)spectrum.fundamental_hz - 100000.0),
           fabs((double)measurement.components[0].amplitude_mv - 80.0),
           fabs((double)measurement.components[1].amplitude_mv - 30.0),
           fabs((double)measurement.urms_mv - expected_rms),
           fabs((double)measurement.upp_mv - expected_upp));
    return 1;
}

int main(void)
{
    int passed = 1;

    passed &= TestMeasurementConversion();
    passed &= TestPhaseCalibration();
    passed &= TestCompetitionUppPhaseCompensation();
    passed &= TestPhaseCompensationFallback();
    passed &= TestMissingCalibration();
    passed &= TestProductionCalibration();
    passed &= TestCalibrationProfiles();
    passed &= TestWaveformCycles();
    passed &= TestEndToEndMvLimits();
    return passed ? 0 : 1;
}
