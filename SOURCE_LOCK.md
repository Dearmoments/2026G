# 2026 G 题源码锁定说明

最后更新：`2026-08-03 17:20:54 +08:00`

## 锁定提交

| 组件 | 来源仓库 | 锁定提交 | 说明 |
|---|---|---|---|
| STM32 | `Dearmoments/programmable-filter-digital` | `4585502fc486e6b5cff8079cb0716b113b1bdbd0` | 已从 `f57d8b77a69cfcca6bc5118b0c098f081b9f665c` 快进推送；远端 `feature/2026g-hmi-cleanup` 已校验指向该锁定提交 |
| FPGA | `Dearmoments/FPGAProTwo` | `ef0fb71c767e0fddb7d1c15d22a7a1dec953b1a6` | 按固定 SHA 导出，未跟随分支头漂移 |
| 最终仓库基线 | `Dearmoments/2026G` | `90c531d25e84305fbce3d77107e825cf32f7afdb` | 本地整理分支为 `release/2026g-final-sync` |

来源均在隔离克隆的 detached HEAD 中验证，未操作原 STM32、FPGA 工作区。

## 同步与一致性

同步脚本默认只生成 dry-run 清单，只有显式指定 `-Apply` 才更新目标
目录。基线仓库 dry-run 结果为：新增 17、修改 27、删除 0；应用后复跑
结果为 0 项差异。清单见
[Evidence/Source/source-sync-dry-run.csv](Evidence/Source/source-sync-dry-run.csv)。

逐文件 SHA256 锁定检查结果：

- 非文档文件：1,514 / 1,514 与来源工作树一致；
- 文档状态修正：5 个 Markdown 文件；
- 缺失或哈希不一致的非文档文件：0。

完整清单见
[Evidence/Source/source-lock-manifest.csv](Evidence/Source/source-lock-manifest.csv)。
验证范围包括 `.c`、`.h`、`.s`、`.v`、`.sv`、工程配置、HMI 和来源中
其他非 Markdown 跟踪文件。

## 文档状态修正边界

以下 5 个文档只更新日期、验证状态和证据入口，未修改运行代码：

- `STM32/README.md`
- `STM32/Docs/G题无屏联调与标定说明.md`
- `STM32/Docs/G题串口屏接线与联调说明.md`
- `STM32/Docs/STM32F407端口资源基底.md`
- `FPGA/README.md`

HMI 源文件保持锁定字节：18,189,419 字节，SHA256
`9B03C2E1E9AA5F966C45726E89A0162CE7500E041A4636C29F5502801AC7C908`。

该文件由提交 `39cb29d388ab48026f847eaa2e9689fa6bfbab1c` 在
2026-07-31 引入，晚于 2026-07-30 的 `95479B51...B9A3D` 版本。MCU 的
双信号源切换逻辑在 2026-08-01 才加入，而队友包含屏端信号源切换的
最终 HMI 未进入仓库。用户已明确授权正式交付采用当前已知较新的旧 HMI
工程，因此屏端信号源参数切换不属于本次 HMI 交付基线。
