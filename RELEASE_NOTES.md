# 2026 G 题 v1.0 发布说明

最后更新：`2026-08-03 16:55:00 +08:00`

状态：`v1.0 已准备，尚未正式发布`

## 本版内容

- 按固定 SHA 同步 STM32 与 FPGA 最终源码；
- 纳入 Git LFS 管理的锁定 HMI 源文件；
- 经用户授权采用较新已知旧 HMI，屏端信号源参数切换不纳入本版；
- 将最终设计报告生成脱敏公开 DOCX/PDF；
- 汇总 Host、Keil、ModelSim、Quartus、报告渲染和整机验证证据；
- 移除根目录旧报告、旧交接、过时方案和旧版 `SHA256SUMS.txt`；
- 增加来源锁定、发布门禁、同步和打包工具。

## 已验证

- GCC 15.2.0 四组 Host 测试全部通过；
- Keil MDK 5.41 / ARM Compiler 5.06 update 7：
  `0 Error(s), 0 Warning(s)`；
- ModelSim 2020.1：`PASS: g_filter_precision`；
- Quartus Prime 18.0 Build 614：Full Compilation 成功，0 errors；
- USART HMI 1.68.1.3037：锁定 HMI 编译成功，0 个错误、0 个警告，
  已生成并校验 TFT；
- 最终报告保持 9 页，Word 2021 导出并完成逐页视觉检查；
- 用户确认全部模块和既有整机测试均已通过，报告第 9 页记录最终数据。

## 已知警告与发布门禁

Quartus 的 55 条警告已记录，主要涉及未完全约束的板级 I/O、保留 CH2、
DAC 常量输出、PLL 非专用输出路径和 3.3 V I/O 提示；已分析路径 TNS 为
0，最小 setup/hold 裕量分别为 2.753 ns 和 0.112 ns。

当前 HEX、SOF、TFT 三项制品均已生成，但尚未使用本次制品完成烧录后
快速整机回归。因此暂不创建正式交付 ZIP、标签或 Release。详见
[VERIFICATION_STATUS.md](VERIFICATION_STATUS.md)。

本轮未执行 `git commit`、推送、PR、合并、标签或 GitHub Release。
