# 2026 G 题验证状态

最后更新：`2026-08-03 16:55:00 +08:00`

状态仅使用 `PASS / FAIL / PENDING / N/A`。既有整机功能项依据用户确认和
最终报告记录为 `PASS`；“本次重新生成制品的最终烧录回归”单独作为
发布门禁，不与既有验证混淆。

## 来源、构建与报告

| 验证项 | 状态 | 日期 | 条件 | 锁定 SHA / 哈希 | 证据 |
|---|---|---|---|---|---|
| 来源同步与非文档文件一致性 | PASS | 2026-08-03 | 隔离克隆、逐文件 SHA256 | STM32 `4585502`；FPGA `ef0fb71` | [source-lock-manifest.csv](Evidence/Source/source-lock-manifest.csv) |
| HMI Git LFS 实体 | PASS | 2026-08-03 | 18,189,419 字节；非指针 | `9B03C2E1...C7C908` | [HMI_INTEGRITY.md](Evidence/STM32/HMI/HMI_INTEGRITY.md) |
| HostSpectrum | PASS | 2026-08-03 | GCC 15.2.0；`-Wall -Wextra -Werror` | STM32 `4585502` | [HostSpectrum.log](Evidence/STM32/Host/HostSpectrum.log) |
| HostMeasurement | PASS | 2026-08-03 | GCC 15.2.0；`-Wall -Wextra -Werror` | STM32 `4585502` | [HostMeasurement.log](Evidence/STM32/Host/HostMeasurement.log) |
| HostFrequencyDisplay | PASS | 2026-08-03 | GCC 15.2.0；`-Wall -Wextra -Werror` | STM32 `4585502` | [HostFrequencyDisplay.log](Evidence/STM32/Host/HostFrequencyDisplay.log) |
| HostHmi | PASS | 2026-08-03 | GCC 15.2.0；`-Wall -Wextra -Werror` | STM32 `4585502` | [HostHmi.log](Evidence/STM32/Host/HostHmi.log) |
| Keil Rebuild | PASS | 2026-08-03 | MDK 5.41；ARMCC 5.06 update 7；0 errors / 0 warnings | STM32 `4585502` | [keil-rebuild-20260803.log](Evidence/STM32/Keil/keil-rebuild-20260803.log) |
| STM32 HEX 生成 | PASS | 2026-08-03 | Keil Rebuild 输出；不入 Git | `EA46D895...18FBA` | [keil-rebuild-20260803.log](Evidence/STM32/Keil/keil-rebuild-20260803.log) |
| ModelSim 定点滤波 | PASS | 2026-08-03 | Intel FPGA Starter Edition 2020.1；0 errors / 0 warnings | FPGA `ef0fb71` | [vsim.log](Evidence/FPGA/ModelSim/vsim.log) |
| Quartus Full Compilation | PASS | 2026-08-03 | Prime 18.0 Build 614；0 errors / 55 warnings | FPGA `ef0fb71` | [quartus-full-compilation.log](Evidence/FPGA/Quartus/quartus-full-compilation.log) |
| Quartus 资源与时序 | PASS | 2026-08-03 | 1,189 LE；TNS 0；最小 setup 2.753 ns；hold 0.112 ns | FPGA `ef0fb71` | [ADC_RAM_G.fit.summary](Evidence/FPGA/Quartus/ADC_RAM_G.fit.summary)、[ADC_RAM_G.sta.summary](Evidence/FPGA/Quartus/ADC_RAM_G.sta.summary) |
| FPGA SOF 生成 | PASS | 2026-08-03 | Full Compilation 输出；不入 Git | `CF302EC4...EE4E0` | [ADC_RAM_G.flow.rpt](Evidence/FPGA/Quartus/ADC_RAM_G.flow.rpt) |
| 最终 DOCX/PDF | PASS | 2026-08-03 | Word 2021；9 页；脱敏；逐页检查 | DOCX `D7E1AE74...6852`；PDF `7C321282...0CF5` | [ORIGIN.md](Report/ORIGIN.md)、[RENDER_CHECK.md](Evidence/Report/RENDER_CHECK.md) |

Quartus 的 55 条警告已分类记录，包括外部 I/O 时序未完全约束。该行的
`PASS` 表示 Full Compilation 成功且已分析路径无负裕量，不表示完整
板级静态时序签核。

## 既有整机功能验证

以下项目均对应锁定 STM32/FPGA/HMI 基线，证据入口为
[USER_CONFIRMATION.md](Evidence/Field/USER_CONFIRMATION.md) 和
`Report/G题设计报告_最终版.pdf` 第 9 页。

| 验证项 | 状态 | 日期 | 条件 | 锁定 SHA | 证据 |
|---|---|---|---|---|---|
| FPGA ID 与板间通信 | PASS | 2026-08-03 | `0x000004D2`、在线 | STM32 `4585502`；FPGA `ef0fb71` | [用户确认](Evidence/Field/USER_CONFIRMATION.md) |
| 10～500 kHz 单频 | PASS | 2026-08-03 | 六点单频、最终显示值 | 同上 | [最终报告](Report/G题设计报告_最终版.pdf) 第 9 页 |
| 三分量组合 | PASS | 2026-08-03 | 代表性组合及两路数据 | 同上 | [最终报告](Report/G题设计报告_最终版.pdf) 第 9 页 |
| 1 MHz 干扰抑制 | PASS | 2026-08-03 | 干扰加入前后有效分量保持 | 同上 | [用户确认](Evidence/Field/USER_CONFIRMATION.md) |
| 1/3 周期波形 | PASS | 2026-08-03 | 完整快照、首尾闭合 | 同上 | [实机验收记录](STM32/Docs/G题串口屏接线与联调说明.md) |
| 四视图与触摸切换 | PASS | 2026-08-03 | 参数、单周期、三周期、频谱 | 同上 | [实机验收记录](STM32/Docs/G题串口屏接线与联调说明.md) |
| MCU 双标定命令 | PASS | 2026-08-03 | `cmd=4/5`、A/B 表和即时重算 | 同上 | [HostHmi.log](Evidence/STM32/Host/HostHmi.log) |
| HMI 屏端信号源参数切换 | N/A | 2026-08-03 | 队友最终 HMI 未提供；用户授权采用旧工程 | HMI `9B03C2E1...C7C908` | [HMI 版本说明](STM32/Docs/G题串口屏接线与联调说明.md) |
| 无信号处理 | PASS | 2026-08-03 | 2 秒内清空参数、分量和波形 | 同上 | [实机验收记录](STM32/Docs/G题串口屏接线与联调说明.md) |
| 2 秒响应 | PASS | 2026-08-03 | 参数、波形、频谱完整显示 | 同上 | [最终报告](Report/G题设计报告_最终版.pdf) |

## 正式发布门禁

| 验证项 | 状态 | 日期 | 条件 | 锁定 SHA / 哈希 | 证据 |
|---|---|---|---|---|---|
| 锁定 HMI 重新生成 TFT | PASS | 2026-08-03 | USART HMI 1.68.1.3037；0 错误 / 0 警告；5,133,860 字节 | HMI `9B03C2E1...C7C908`；TFT `58198D26...5C422` | [HMI_BUILD.md](Evidence/STM32/HMI/HMI_BUILD.md) |
| 新 HEX/SOF/TFT 烧录后快速回归 | PENDING | 2026-08-03 | 三项制品已齐全；使用本次制品执行九项快速回归 | STM32 `4585502`；FPGA `ef0fb71`；TFT `58198D26...5C422` | 等待本次制品烧录回归 |
| 正式 `v1.0` 交付 ZIP | PENDING | 2026-08-03 | 必验项无 `PENDING/FAIL`，从合并后的 `main` 重建 | 最终标签待创建 | 未执行正式发布操作 |

因此当前不能创建正式标签或 GitHub Release，也不能把 GitHub 自动生成的
Source ZIP 作为交付包。
