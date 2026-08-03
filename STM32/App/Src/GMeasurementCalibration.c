#include "GMeasurementCalibration.h"

#define G_MEASUREMENT_SOURCE_SCALE 0.5f

/*
 * 2026-07-29整机实测基础标定：
 * - 信号源负载设置为High-Z；
 * - 每个频点使用50/100/200/250 mVpp单频正弦；
 * - 每个系数由四档平均h1码值等权、强制过原点最小二乘拟合得到。
 *
 * 比赛现场信号源固定使用50 ohm负载设置，装置保持高阻输入。实测确认
 * 信号源参数设置值与当前High-Z基础标定的换算关系为0.5，因此生产表
 * 统一乘G_MEASUREMENT_SOURCE_SCALE，显示值仍对应信号源参数设置值。
 *
 * 更换模拟前端、增益、终端方式或ADC/FPGA缩放后必须重新标定。
 */
static const GMeasurementCalibrationPoint s_CalibrationPointsA[] =
{
    {  10000.0f, 0.035275259f * G_MEASUREMENT_SOURCE_SCALE },
    {  50000.0f, 0.035068414f * G_MEASUREMENT_SOURCE_SCALE },
    { 100000.0f, 0.034883149f * G_MEASUREMENT_SOURCE_SCALE },
    { 200000.0f, 0.035057586f * G_MEASUREMENT_SOURCE_SCALE },
    { 300000.0f, 0.035663438f * G_MEASUREMENT_SOURCE_SCALE },
    { 400000.0f, 0.035773331f * G_MEASUREMENT_SOURCE_SCALE },
    { 500000.0f, 0.036831843f * G_MEASUREMENT_SOURCE_SCALE }
};

/*
 * 2026-07-31信号源2整机实测标定。
 * 2026-08-01根据500 mVpp扫频原始码值补充360～390 kHz密集点；
 * 2026-08-01根据90 mVpp扫频原始码值补充460～490 kHz密集点；
 * 500 kHz端点保留原多档标定结果。
 */
static const GMeasurementCalibrationPoint s_CalibrationPointsB[] =
{
    {  10000.0f, 0.034647713f * G_MEASUREMENT_SOURCE_SCALE },
    {  20000.0f, 0.034654692f * G_MEASUREMENT_SOURCE_SCALE },
    {  30000.0f, 0.034731901f * G_MEASUREMENT_SOURCE_SCALE },
    {  40000.0f, 0.034697971f * G_MEASUREMENT_SOURCE_SCALE },
    {  50000.0f, 0.034672383f * G_MEASUREMENT_SOURCE_SCALE },

    { 100000.0f, 0.034514723f * G_MEASUREMENT_SOURCE_SCALE },
    { 110000.0f, 0.034182177f * G_MEASUREMENT_SOURCE_SCALE },
    { 120000.0f, 0.034199450f * G_MEASUREMENT_SOURCE_SCALE },
    { 130000.0f, 0.034220091f * G_MEASUREMENT_SOURCE_SCALE },
    { 140000.0f, 0.034260558f * G_MEASUREMENT_SOURCE_SCALE },
    { 150000.0f, 0.034286560f * G_MEASUREMENT_SOURCE_SCALE },

    { 160000.0f, 0.034361432f * G_MEASUREMENT_SOURCE_SCALE },
    { 170000.0f, 0.034409935f * G_MEASUREMENT_SOURCE_SCALE },
    { 180000.0f, 0.034484556f * G_MEASUREMENT_SOURCE_SCALE },
    { 190000.0f, 0.034580238f * G_MEASUREMENT_SOURCE_SCALE },
    { 200000.0f, 0.034668344f * G_MEASUREMENT_SOURCE_SCALE },

    { 250000.0f, 0.035064135f * G_MEASUREMENT_SOURCE_SCALE },
    { 300000.0f, 0.035262632f * G_MEASUREMENT_SOURCE_SCALE },
    { 350000.0f, 0.035258807f * G_MEASUREMENT_SOURCE_SCALE },
    { 360000.0f, 0.035265235f * G_MEASUREMENT_SOURCE_SCALE },
    { 370000.0f, 0.035269975f * G_MEASUREMENT_SOURCE_SCALE },
    { 380000.0f, 0.035309910f * G_MEASUREMENT_SOURCE_SCALE },
    { 390000.0f, 0.035363542f * G_MEASUREMENT_SOURCE_SCALE },
    { 400000.0f, 0.035472616f * G_MEASUREMENT_SOURCE_SCALE },
    { 450000.0f, 0.036142710f * G_MEASUREMENT_SOURCE_SCALE },
    { 460000.0f, 0.036145258f * G_MEASUREMENT_SOURCE_SCALE },
    { 470000.0f, 0.036085584f * G_MEASUREMENT_SOURCE_SCALE },
    { 480000.0f, 0.035984983f * G_MEASUREMENT_SOURCE_SCALE },
    { 490000.0f, 0.036026919f * G_MEASUREMENT_SOURCE_SCALE },
    { 500000.0f, 0.036467973f * G_MEASUREMENT_SOURCE_SCALE }
};

#define G_MEASUREMENT_CALIBRATION_B_COUNT \
    (sizeof(s_CalibrationPointsB) / sizeof(s_CalibrationPointsB[0]))

/* ARM Compiler 5使用C99模式，采用兼容写法执行编译期点数检查。 */
typedef char GMeasurementCalibrationBPointCountMustBe30[
    (G_MEASUREMENT_CALIBRATION_B_COUNT == 30U) ? 1 : -1];

static const GMeasurementCalibration s_CalibrationA =
{
    s_CalibrationPointsA,
    (uint8_t)(sizeof(s_CalibrationPointsA) /
              sizeof(s_CalibrationPointsA[0]))
};

static const GMeasurementCalibration s_CalibrationB =
{
    s_CalibrationPointsB,
    (uint8_t)G_MEASUREMENT_CALIBRATION_B_COUNT
};

static GMeasurementCalibrationProfile s_ActiveProfile =
    G_MEASUREMENT_CALIBRATION_PROFILE_A;

uint8_t GMeasurementCalibration_Select(
    GMeasurementCalibrationProfile profile)
{
    if ((profile != G_MEASUREMENT_CALIBRATION_PROFILE_A) &&
        (profile != G_MEASUREMENT_CALIBRATION_PROFILE_B))
    {
        return 0U;
    }

    s_ActiveProfile = profile;
    return 1U;
}

GMeasurementCalibrationProfile
GMeasurementCalibration_GetActiveProfile(void)
{
    return s_ActiveProfile;
}

const GMeasurementCalibration *GMeasurementCalibration_Get(void)
{
    return (s_ActiveProfile == G_MEASUREMENT_CALIBRATION_PROFILE_B) ?
        &s_CalibrationB :
        &s_CalibrationA;
}
