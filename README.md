# 2026 G 题周期信号测量分析装置

最后更新：`2026-08-03 16:55:00 +08:00`

本仓库是 2026 G 题的正式交付仓库，整合 STM32、FPGA、串口屏源文件、
最终设计报告和可追溯验证证据。源码和报告基线见
[SOURCE_LOCK.md](SOURCE_LOCK.md)，逐项验证状态见
[VERIFICATION_STATUS.md](VERIFICATION_STATUS.md)。

## 交付基线

- STM32：`4585502fc486e6b5cff8079cb0716b113b1bdbd0`
- FPGA：`ef0fb71c767e0fddb7d1c15d22a7a1dec953b1a6`
- HMI：18,189,419 字节，SHA256
  `9B03C2E1E9AA5F966C45726E89A0162CE7500E041A4636C29F5502801AC7C908`
  （用户授权采用该较新已知旧工程；屏端信号源参数切换为 `N/A`）
- 报告：`Report/G题设计报告_最终版.docx` 及同名 PDF

## 目录

```text
README.md
SOURCE_LOCK.md
VERIFICATION_STATUS.md
RELEASE_NOTES.md
STM32/
FPGA/
Report/
Docs/
Evidence/
tools/
```

`HEX`、`SOF`、`TFT` 不进入 Git 历史，只进入正式 Release 交付包；
`.HMI` 源文件使用 Git LFS。

## 当前发布状态

仓库整理、源码锁定、自动化构建、最终报告和现有整机测试状态已经完成
汇总。锁定 HMI 已使用 USART HMI 1.68.1.3037 重新生成 TFT，编译结果为
0 个错误、0 个警告。正式 `v1.0` 尚未发布：本次 HEX、SOF、TFT 尚未
烧录并完成快速整机回归；本分支也尚未执行提交、推送、PR、标签或
GitHub Release 操作。

构建方法见 [Docs/BUILD_AND_FLASH.md](Docs/BUILD_AND_FLASH.md)，发布门禁
见 [Docs/RELEASE_CHECKLIST.md](Docs/RELEASE_CHECKLIST.md)。
