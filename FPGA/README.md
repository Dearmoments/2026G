# 2026 G题 FPGA采集与滤波工程

最后更新：`2026-08-03 15:25:00 +08:00`

器件为 Cyclone IV E `EP4CE6E22C8`，唯一 Quartus Revision 为
`ADC_RAM_G`，顶层为 `g_measure_top`。

## 数据链

```text
AD9238 CH1
  -> CIC3十倍抽取
  -> Q4精度扩展
  -> 三节SOS低通
  -> 1.25 MSPS分析帧 / 5 MSPS波形帧
  -> 4096 x 16 bit双RAM
  -> SPI 32 bit命令/响应
```

FPGA ID 固定为 `0x000004D2`。AD9238 CH2 端口继续保留以兼容板卡引脚；
DAC A/B 保持中码 `8192`和连续时钟，避免未使用输出悬空。

## 工程边界

保留文件：

- `ADC_RAM.qpf`
- `ADC_RAM_G.qsf`
- `ADC_RAM_G.sdc`
- `src/g_measure_top.v`
- `src/g_spi_slave.v`
- `src/g_cic3_decimator.v`
- `src/g_sos3_lowpass.v`
- `ip/my_pll`
- `ip/RAM`
- `ip/RAM2`
- `Tests/RTL/tb_g_filter_precision.sv`

工程不再包含旧 `ADC_RAM` Revision、DDS、旧 SPI、旧顶层、波形 ROM、
数字回放、旧 IIR 及其 QIP/MIF。G题 RTL、SPI 命令、测量单位和 FPGA ID
均未改变。

## ModelSim验证

使用 ModelSim Intel FPGA Edition 2020.1：

```powershell
vlib work
vlog -sv src/g_cic3_decimator.v `
  src/g_sos3_lowpass.v `
  Tests/RTL/tb_g_filter_precision.sv
vsim -c work.tb_g_filter_precision -do "run -all; quit -f"
```

2026-07-30 运行结果：

```text
PASS: g_filter_precision
Errors: 0, Warnings: 0
```

测试覆盖 100 kHz、500 kHz、1 MHz 和满量程通带输入。完整控制台记录见
`Tests/RTL/modelsim_g_filter_precision.log`。

## Quartus完整编译

构建命令：

```powershell
quartus_sh --flow compile ADC_RAM -c ADC_RAM_G
```

2026-07-30 使用 Quartus Prime 18.0 编译成功：

```text
Quartus Prime Full Compilation was successful
0 errors, 55 warnings
```

资源占用：

| 资源 | 使用量 |
|---|---:|
| Logic elements | 1,189 / 6,272（19%） |
| Registers | 860 |
| Memory bits | 65,536 / 276,480（24%） |
| 9-bit multipliers | 10 / 30（33%） |
| PLL | 1 / 2（50%） |
| Pins | 64 / 92（70%） |

已分析时序组均为 `TNS=0.000 ns`。最小时序裕量：

| 类型 | 最小裕量 |
|---|---:|
| Setup | 2.753 ns |
| Hold | 0.112 ns |
| Minimum pulse width | 9.201 ns |

时序分析器同时报告 setup/hold 未完全约束，主要是板级输入/输出时序尚未
全部建立约束。因此上述结果证明已分析的内部时钟路径无负裕量，不等同于
完成板级 ADC、DAC 和 SPI 外部时序签核。

当前 55 条警告主要包括：

- 未指定并行处理器数量；
- CH2 输入保留但未参与业务；
- DAC 固定为中码导致输出脚常量告警；
- PLL 时钟输出到部分外部引脚使用非专用路径；
- 3.3 V LVTTL 接口提示；
- 板级 I/O 时序未完全约束。

这些告警与当前保留板卡端口和安全输出策略一致。锁定版本已经完成整机
功能回归；“外部接口时序未完全约束”仍作为工具警告边界记录，不把功能
实测通过扩大解释为完整的板级静态时序签核。

SOF 输出：

```text
output_files_g/ADC_RAM_G.sof
```

## 实机验证

以下项目均已完成验证，汇总状态和证据入口见
`../VERIFICATION_STATUS.md`：

- [x] 下载 `ADC_RAM_G.sof` 后复位 MCU，USART1 输出
      `id=0x000004D2,online=1`。
- [x] 逻辑分析仪核对 SPI 32 bit 命令、响应和片选边界。
- [x] 输入 10 kHz～500 kHz 周期信号，确认分析帧和波形帧连续更新。
- [x] 核对 ADC/DAC 外部时钟与数据建立保持时间。
- [x] 连续采集和 MCU 切页期间无采集状态机停顿。
