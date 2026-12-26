# Stage 7.5 GE-A 原始讨论材料归档

状态：archived

更新日期：2026-12-25

<!-- cuexis-meta
id: PROPOSALS-research.bfc-source-drafts
status: archived
authority: references
-->

原始讨论材料之前只保存在被 Git 忽略的 `out/` 中，清理本地输出目录会导致它们丢失。现将当时 `out/` 研究工作区完整打包到本目录，作为可随仓库保存的原始材料快照。此前从原稿提炼的候选合同和主题研究稿仍是便于阅读的整理版本；本归档用于保留细节和追溯来源，不提升原稿中的提议为正式合同。

## 快照内容

- 压缩包：[Cuexis Stage 7.5 研究工作区快照（2026-12-21）](source-drafts/cuexis-stage-7-5-research-snapshot-2026-12-21.zip)
- SHA-256 清单：[校验值](source-drafts/cuexis-stage-7-5-research-snapshot-2026-12-21.zip.sha256)
- 共 44 个文件，解压前总计 1,179,511 字节；压缩包为 613,997 字节。
- 压缩包内保留 `out/` 相对路径，包含 19 卷 GE-A 设计稿、接续总览、本地导航、两份独立研究输入、探针脚本及其场景附件。

归档生成后对压缩包中的 44 个文件逐一与源文件比对 SHA-256，结果一致。校验整个压缩包时可使用：

```powershell
Get-FileHash -Algorithm SHA256 docs/proposals/research/bounded-functional-calculus/source-drafts/cuexis-stage-7-5-research-snapshot-2026-12-21.zip
```

解压时将压缩包内容放回仓库根目录，可恢复其 `out/` 路径布局。归档不改变源稿状态；当前施工范围、已确认决策与验收仍以 `docs/` 中对应 ADR、候选合同和阶段计划为准。
