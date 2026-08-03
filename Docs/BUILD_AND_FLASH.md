# 构建与烧录说明

最后更新：`2026-08-03 16:55:00 +08:00`

## STM32

Keil 工程：

```text
STM32/MDK-ARM/stm32_FilterShell_2026GA.uvprojx
```

命令行 Rebuild 应使用 Keil MDK 5.41 和 ARM Compiler 5.06 update 7。
优先读取环境变量 `KEIL_UV4`，未配置时由操作者指定本机 `UV4.exe`：

```powershell
& $env:KEIL_UV4 -r `
  .\STM32\MDK-ARM\stm32_FilterShell_2026GA.uvprojx `
  -t stm32_FilterShell_2026GA -j0 -o keil-rebuild.log
```

门禁为 `0 Error(s), 0 Warning(s)`。生成的 HEX 只复制到 Release 组装
目录，不提交到 Git。

## FPGA

Quartus 工程：

```text
FPGA/ADC_RAM.qpf
```

固定 Revision 为 `ADC_RAM_G`：

```powershell
quartus_sh --flow compile ADC_RAM -c ADC_RAM_G
```

门禁为 Full Compilation 成功且 0 errors。SOF 只复制到 Release 组装
目录，不提交到 Git。55 条已知警告及其边界见
`../VERIFICATION_STATUS.md`。

ModelSim 回归：

```powershell
vlib work
vlog -sv src/g_cic3_decimator.v `
  src/g_sos3_lowpass.v `
  Tests/RTL/tb_g_filter_precision.sv
vsim -c tb_g_filter_precision -do "run -all; quit -f"
```

门禁输出为 `PASS: g_filter_precision`，Errors/Warnings 均为 0。

## 串口屏

源文件为 `STM32/HMI/ds_final1.HMI`。必须使用 TJC 编辑器从该锁定源
重新生成 TFT，并记录编辑器版本、文件大小和 SHA256。TFT 不提交 Git，
只放入正式交付 ZIP。

本次正式候选使用 USART HMI 1.68.1.3037 生成：编译为 0 个错误、
0 个警告，TFT 大小为 5,133,860 字节，SHA256 为
`58198D26D0C2BD8F0B7A8FB2D0E7008BE8E636DD47322D42AD382E04D055C422`。
完整记录见
[`HMI_BUILD.md`](../Evidence/STM32/HMI/HMI_BUILD.md)。

## 烧录后快速回归

依次检查 FPGA ID、单频、三分量、1 MHz 干扰、1/3 周期、四视图、
无信号和 2 秒响应。MCU 的双标定命令由 HostHmi 保证；用户授权的旧
HMI 不含屏端信号源切换，该项为 `N/A`。只有新生成的 HEX、SOF、TFT
均已烧录并通过回归，才可生成正式 `v1.0` 交付包。
