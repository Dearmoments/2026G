#include "GFrequencyDisplay.h"

#include <stdint.h>
#include <stdio.h>

static int Expect(
    const char *name,
    uint32_t actual,
    uint32_t expected)
{
    if (actual != expected)
    {
        printf("FAIL %s actual=%lu expected=%lu\n",
               name,
               (unsigned long)actual,
               (unsigned long)expected);
        return 0;
    }
    return 1;
}

static int TestImmediateAndHarmonics(void)
{
    GFrequencyDisplayFilter filter;
    uint32_t fundamental_hz;
    int passed = 1;

    GFrequencyDisplay_Init(&filter);
    passed &= Expect(
        "40.007k immediate",
        GFrequencyDisplay_Update(&filter, 40007.0f),
        40000UL);

    GFrequencyDisplay_Reset(&filter);
    fundamental_hz =
        GFrequencyDisplay_Update(&filter, 10503.0f);
    passed &= Expect("10.503k quantized",
                     fundamental_hz,
                     10500UL);
    passed &= Expect("H3",
                     GFrequencyDisplay_GetHarmonic(
                         fundamental_hz,
                         3U),
                     31500UL);
    passed &= Expect("H4",
                     GFrequencyDisplay_GetHarmonic(
                         fundamental_hz,
                         4U),
                     42000UL);

    if (passed != 0)
    {
        printf("PASS immediate display and harmonic mapping\n");
    }
    return passed;
}

static int TestRollingMedian(void)
{
    static const float samples_hz[] =
    {
        40007.0f,
        39990.0f,
        40260.0f,
        40020.0f,
        39980.0f
    };
    GFrequencyDisplayFilter filter;
    uint32_t display_hz = 0UL;
    uint8_t index;

    GFrequencyDisplay_Init(&filter);
    for (index = 0U;
         index < (uint8_t)(sizeof(samples_hz) /
                           sizeof(samples_hz[0]));
         index++)
    {
        display_hz =
            GFrequencyDisplay_Update(
                &filter,
                samples_hz[index]);
    }

    if (Expect("rolling median", display_hz, 40000UL) == 0)
    {
        return 0;
    }

    printf("PASS five-sample rolling median\n");
    return 1;
}

static int TestResetAndBounds(void)
{
    GFrequencyDisplayFilter filter;
    uint32_t frequency_hz;
    int passed = 1;

    GFrequencyDisplay_Init(&filter);
    (void)GFrequencyDisplay_Update(&filter, 40260.0f);
    (void)GFrequencyDisplay_Update(&filter, 40270.0f);
    (void)GFrequencyDisplay_Update(&filter, 40280.0f);
    GFrequencyDisplay_Reset(&filter);

    passed &= Expect(
        "reset removes history",
        GFrequencyDisplay_Update(&filter, 100007.0f),
        100000UL);
    passed &= Expect("lower bound",
                     GFrequencyDisplay_Quantize(10000UL),
                     10000UL);
    passed &= Expect("upper bound",
                     GFrequencyDisplay_Quantize(500000UL),
                     500000UL);
    passed &= Expect("invalid resets",
                     GFrequencyDisplay_Update(&filter, 0.0f),
                     0UL);
    passed &= Expect("invalid count",
                     (uint32_t)filter.count,
                     0UL);

    for (frequency_hz = 10000UL;
         frequency_hz <= 500000UL;
         frequency_hz += 137UL)
    {
        uint32_t quantized =
            GFrequencyDisplay_Quantize(frequency_hz);
        uint32_t error = (quantized >= frequency_hz) ?
            (quantized - frequency_hz) :
            (frequency_hz - quantized);

        if (error > 250UL)
        {
            printf("FAIL quantization bound f=%lu q=%lu err=%lu\n",
                   (unsigned long)frequency_hz,
                   (unsigned long)quantized,
                   (unsigned long)error);
            passed = 0;
            break;
        }
    }

    if (passed != 0)
    {
        printf("PASS reset, 10..500k bounds and <=250Hz error\n");
    }
    return passed;
}

int main(void)
{
    int passed = 1;

    passed &= TestImmediateAndHarmonics();
    passed &= TestRollingMedian();
    passed &= TestResetAndBounds();
    return passed ? 0 : 1;
}
