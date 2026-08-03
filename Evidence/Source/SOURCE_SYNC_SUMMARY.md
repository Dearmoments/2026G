# 来源同步记录

最后更新：`2026-08-03 15:38:00 +08:00`

同步前在最终仓库基线的独立 worktree 上执行 dry-run：

| 操作 | 数量 |
|---|---:|
| ADD | 17 |
| MODIFY | 27 |
| DELETE | 0 |

应用后重新导出锁定提交并比较，ADD/MODIFY/DELETE 均为 0。HMI 在同步
前后均通过大小和 SHA256 门禁。初始明细见 `source-sync-dry-run.csv`；
最终逐文件来源锁定见 `source-lock-manifest.csv`。
