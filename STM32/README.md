# 2026 G题 STM32测量工程

最后更新：`2026-08-03 16:05:00 +08:00`

本目录是周期信号测量分析装置的STM32F407ZG最小交付工程，仅保留：

- FPGA SPI通信与4096点采集；
- CMSIS-DSP频谱分析、谱峰插值和谐波识别；
- 双信号源幅值标定切换、`Upp`、真`Urms`和波形重建；
- USART1 ASCII调试协议及1/3周期切换；
- USART2串口屏、四视图适配、非阻塞`add`绘图和频谱文字标签；
- MCU 保留 `cmd=4/5` 双标定命令兼容，正式 HMI 采用用户授权的旧工程，
  不要求屏端信号源参数切换按钮。

## 入口与接口

主循环固定为：

```text
HAL_Init
  -> SystemClock_Config
  -> MX_GPIO_Init
  -> MX_SPI1_Init
  -> MX_USART1_UART_Init
  -> MX_USART2_UART_Init
  -> GSerial_Init
  -> HmiPanel_Init / HmiPanel_ShowBoot
  -> GSignalFlow_Init
  -> GHmiAdapter_Init
  -> GSignalFlow_Process
  -> GHmiAdapter_Process
  -> HmiPanel_ProcessTx
```

引脚：

| 功能 | STM32引脚 |
|---|---|
| FPGA片选 | PA4 |
| SPI1 SCK/MISO/MOSI | PA5/PA6/PA7 |
| USART1 TX/RX | PA9/PA10 |
| USART2 TX/RX | PA2/PA3 |
| DAC7811未选中保护 | PA1持续高电平 |
| SWDIO/SWCLK | PA13/PA14 |

USART1为`115200 8N1`，USART2为`921600 8N1`。USART1协议保持
`G_FLOW`、`G_MEAS`、`G_WAVE`、`G_WAVE_DATA`和`G_CMD`兼容；发送
ASCII字符`1`或`3`切换波形周期。USART2连接串口屏，默认
`s0 objid=1`。

## 构建

Keil工程：

```text
MDK-ARM/stm32_FilterShell_2026GA.uvprojx
```

已验证使用Keil MDK 5、ARM Compiler 5.06 update 7构建，结果为
`0 Error(s), 0 Warning(s)`。最终占用和构建时间以
`Docs/G题串口屏接线与联调说明.md`中的最新记录为准。生成的HEX位于：

```text
MDK-ARM/stm32_FilterShell_2026GA/stm32_FilterShell_2026GA.hex
```

详细命令和测试方法见`Docs/G题串口屏接线与联调说明.md`。

## 目录边界

- `App`：G题业务算法；
- `BSP`：FPGA通信和`HmiPanel`；
- `Core`：CubeMX初始化、`GSerial`和统一UART回调分发；
- `Drivers`：完整HAL、CMSIS和CMSIS-DSP；
- `Tests`：Windows主机算法测试；
- `Docs`：无屏联调、标定和实测记录。

本工程不包含旧LCD、矩阵键盘、DAC7811驱动、ADS1256、MCU ADC自检和
旧IIR滤波器业务。PA1仅作为物理DAC7811的未选中安全输出。

串口屏接线、控件约定、版本机制和已完成的实机验收记录见
`Docs/G题串口屏接线与联调说明.md`；交付级汇总见
`../VERIFICATION_STATUS.md`。
