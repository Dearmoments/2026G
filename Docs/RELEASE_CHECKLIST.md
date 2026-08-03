# v1.0 正式发布门禁

最后更新：`2026-08-03 16:55:00 +08:00`

- [x] STM32 固定提交已在隔离克隆验证。
- [x] FPGA 固定提交已在隔离克隆验证。
- [x] HMI LFS 实体大小和 SHA256 正确。
- [x] 用户授权采用当前锁定旧 HMI；屏端信号源参数切换记为 `N/A`。
- [x] 四组 Host 测试通过。
- [x] Keil Rebuild 为 0 errors / 0 warnings。
- [x] ModelSim 输出 `PASS: g_filter_precision`。
- [x] Quartus Full Compilation 成功并记录预期警告。
- [x] 最终 DOCX/PDF 完成最小修正、脱敏和逐页检查。
- [x] 现有模块与整机测试由用户确认全部通过。
- [x] 使用 USART HMI 1.68.1.3037 从锁定 HMI 重新生成并校验 TFT。
- [ ] 烧录本次重新生成的 HEX、SOF、TFT 后执行快速整机回归。
- [ ] `VERIFICATION_STATUS.md` 中无必验项 `PENDING` 或 `FAIL`。
- [ ] 获得 `git commit`、推送、PR、合并、标签和 Release 的明确授权。
- [ ] 合并后从实际 `main` 重新构建并生成正式交付 ZIP。

任一必验项未完成时，不得创建 `2026g-final-v1.0` 标签或正式 Release。
