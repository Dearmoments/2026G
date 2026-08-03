#include "GFrequencyDisplay.h"

#include <stddef.h>
#include <string.h>

static uint32_t GFrequencyDisplay_RoundPositive(float value)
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

static uint32_t GFrequencyDisplay_GetMedian(
    const GFrequencyDisplayFilter *filter)
{
    uint32_t sorted[G_FREQUENCY_DISPLAY_HISTORY_SIZE];
    uint8_t index;

    memcpy(sorted,
           filter->history_hz,
           (size_t)filter->count * sizeof(sorted[0]));

    for (index = 1U; index < filter->count; index++)
    {
        uint32_t value = sorted[index];
        uint8_t position = index;

        while ((position > 0U) &&
               (sorted[position - 1U] > value))
        {
            sorted[position] = sorted[position - 1U];
            position--;
        }
        sorted[position] = value;
    }

    if ((filter->count & 1U) != 0U)
    {
        return sorted[filter->count / 2U];
    }

    return (uint32_t)(
        ((uint64_t)sorted[filter->count / 2U - 1U] +
         (uint64_t)sorted[filter->count / 2U] +
         1ULL) /
        2ULL);
}

void GFrequencyDisplay_Init(GFrequencyDisplayFilter *filter)
{
    GFrequencyDisplay_Reset(filter);
}

void GFrequencyDisplay_Reset(GFrequencyDisplayFilter *filter)
{
    if (filter == NULL)
    {
        return;
    }

    memset(filter, 0, sizeof(*filter));
}

uint32_t GFrequencyDisplay_Update(
    GFrequencyDisplayFilter *filter,
    float raw_frequency_hz)
{
    uint32_t rounded_hz;
    uint32_t filtered_hz;

    if (filter == NULL)
    {
        return 0UL;
    }

    rounded_hz =
        GFrequencyDisplay_RoundPositive(raw_frequency_hz);
    if (rounded_hz == 0UL)
    {
        GFrequencyDisplay_Reset(filter);
        return 0UL;
    }

    filter->history_hz[filter->next_index] = rounded_hz;
    filter->next_index++;
    if (filter->next_index >= G_FREQUENCY_DISPLAY_HISTORY_SIZE)
    {
        filter->next_index = 0U;
    }
    if (filter->count < G_FREQUENCY_DISPLAY_HISTORY_SIZE)
    {
        filter->count++;
    }

    filtered_hz = (filter->count < 3U) ?
        rounded_hz :
        GFrequencyDisplay_GetMedian(filter);
    return GFrequencyDisplay_Quantize(filtered_hz);
}

uint32_t GFrequencyDisplay_Quantize(uint32_t frequency_hz)
{
    uint64_t quantized;

    if (frequency_hz == 0UL)
    {
        return 0UL;
    }

    quantized =
        ((uint64_t)frequency_hz +
         (uint64_t)(G_FREQUENCY_DISPLAY_RESOLUTION_HZ / 2UL)) /
        (uint64_t)G_FREQUENCY_DISPLAY_RESOLUTION_HZ;
    quantized *= (uint64_t)G_FREQUENCY_DISPLAY_RESOLUTION_HZ;

    return (quantized > 0xFFFFFFFFULL) ?
        0xFFFFFFFFUL :
        (uint32_t)quantized;
}

uint32_t GFrequencyDisplay_GetHarmonic(
    uint32_t fundamental_hz,
    uint8_t harmonic)
{
    uint64_t frequency =
        (uint64_t)fundamental_hz * (uint64_t)harmonic;

    return (frequency > 0xFFFFFFFFULL) ?
        0xFFFFFFFFUL :
        (uint32_t)frequency;
}
