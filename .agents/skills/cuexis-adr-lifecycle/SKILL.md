---
name: cuexis-adr-lifecycle
description: 创建、审议、接受、修订或替代 Cuexis ADR 时使用，覆盖 proposed/candidate 起草、owner 接受记录、authority 与 ADR 索引同步、部分接受、历史保留和 superseded 关系；也响应“新增 ADR、接受 ADR、把 ADR 标为已取代、更新决策状态”等请求。阶段排期与任务验收使用 cuexis-stage-planning；字段级 Spec 或实施报告单独维护。
---
# Cuexis ADR 生命周期

## 路由与边界

ADR 保存决策、理由、取舍、影响和接受记录。字段级合同归 Spec，实施与验证证据归报告或任务，阶段顺序归阶段计划。ADR 可以要求这些文档如何变化，不能替代它们。

开始前读 `docs/MAP.md`，按任务读 `docs/CURRENT_STATUS.md`、`docs/DOCUMENTATION_POLICY.md`、`docs/adr/README.md`、`docs/templates/adr.md` 和相邻 ADR。涉及现行 API、schema、CLI、预算或 wire 时，用代码、schema 和 CMake 核验事实。

新 ADR 放在 `docs/adr/NNNN-kebab-title.md`，编号四位且全局唯一。直接复制 ADR 模板，保留 H1、状态、日期、`cuexis-meta` 和章节结构，用正文替换占位。默认从 `状态：proposed（待接受）`、`status: candidate`、`authority: none` 开始，新增后同步更新 `docs/adr/README.md` 使文件可达。

## 接受凭证

接受 ADR 必须有具名 owner、日期、决定和可追溯记录。没有凭证时保留 proposed/candidate 并请求补齐，不自行授予权威。

接受后在同一变更中向已有 `## 接受记录` 章节追加记录，不创建重复 H2；再把可见状态改为 `已接受`，把元数据改为 `status: accepted`、`authority: owns`，并更新 ADR 索引。决策影响公共头、schema、CLI、预算常量或 wire 时，同一提交同步对应合同文档。

局部接受、限定冻结或候选合同获得有限权威时，正文和索引写清接受范围及未接受条目。只有 owner 接受使 ADR 真正拥有该范围时才提高 authority，不把局部样例推广成所有 candidate ADR 的默认状态。

接受决策不等于已实现、已验收或已发布。保留实施状态和证据链接；没有实际运行的测试、hosted、设备或性能项如实写未验证。

## 修改、部分替代与失效历史

发现事实或表述错误时，补充有证据的订正，不改写原决策含义和接受记录。决策语义变化时新建下一份 ADR，写明它取代或修订的旧 ADR、受影响条款、生效范围和迁移。

部分替代要逐项列出被替代条款与仍有效条款，不能把整篇 ADR 标成历史。完整替代前先确保新 ADR 已覆盖替代范围，避免旧权威失效而新权威尚不完整。

替代时保留旧 ADR 原文、接受记录和失败历史，增加替代日期、替代 ADR 链接和准确范围，并同步旧、新 ADR 的索引状态。可见状态明确写 `superseded` 或“已由 ADR NNNN 取代”；机器状态和 authority 按实际治理枚举及剩余权威选择，不删除旧文件，不抹掉历史结论。

索引状态、正文可见状态和机器元数据必须在同一变更中同步。新 ADR 必须有唯一元数据 ID，文件名和 ADR 编号通过治理检查。

## 验证

文档变更后运行：

```powershell
python -B tools/check_docs.py
python -B tools/verification/check_docs_facts.py
```

需要单独核对 ADR 文件名、编号、元数据、链接和主题所有权时运行：

```powershell
python -B tools/verification/check_docs_governance.py
```

生成页或索引元数据受影响时先刷新生成器，再运行 `python -B tools/verification/gen_docs_map.py --check` 和事实检查。报告结论只按实际证据写“成立 / 部分成立 / 不成立 / 无法核实”，未运行项如实写未验证。
