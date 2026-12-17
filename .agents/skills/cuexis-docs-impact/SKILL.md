---
name: cuexis-docs-impact
description: 在 Cuexis 中根据代码或 PR 差异识别受影响的文档合同，处理生成页、执行文档检查，或起草 PR 的 Docs impact。适用于公共头、schema、CLI、预算、wire、依赖和构建目标变更，以及判断某个 diff 是否需要改文档。
---

从工作树根目录操作。先确定用户要的是影响分析、PR 文字，还是实际同步文档。分析或代拟时只读；用户指定基准或有既存未提交改动时区分本次 diff、暂存区和其他人的变更。

1. 沿 `docs/MAP.md` 的变更路由找负责定义行为的合同。核对变更前后的调用者可观察行为及对应代码、schema 或 CMake。公共头、schema、CLI、预算或 wire 变化须在同一提交同步相应合同。多个文档谈到同一事实时，修订拥有该主题的文档，摘要指向它。若发现已有合同与实现冲突，按 `docs/CURRENT_STATUS.md` 的 `current_register` 登记差异，保留已接受的决定，把需要裁定的内容写清楚。
2. 按变更内容选择仓库已有入口。API 签名和语义查 `docs/api/README.md`；格式与 wire 查 `docs/formats/README.md` 及对应规范；依赖增删按 `docs/guides/DEPENDENCY_POLICY.md` 核对整套记录。生成内容可先运行下列脚本的 `--check`；获授权同步时在源输入正确后运行对应生成器，再复查实际 diff。

   | 变更 | 对应操作（脚本位于 `tools/verification/`） |
   | --- | --- |
   | 文档路由、状态、合同元数据或版本影响 MAP | `gen_docs_map.py` 同步 MAP 和 AGENTS 的生成块 |
   | `engine/chart/include/cuexis/chart/limits.hpp` 预算 | `gen_docs_limits.py` 刷新 `docs/guides/LIMITS.md`，检查合同内的旧数值。遇到重复的预算清单，将该处换成指向生成页的链接，保留调用方可收紧等语义 |
   | 诊断码表 | `gen_docs_codes.py` 刷新 `docs/guides/DIAGNOSTIC_CODES.md` |
   | Player 选项 | 核对 `app/player/src/player_options.cpp` 与 `gen_player_options.py` 中的说明表，刷新 `docs/guides/PLAYER_OPTIONS.md` |
   | 构建 target | 依 `docs/guides/BUILDING.md` 用适用配置真实生成的 `cuexis-targets.txt` 核对目标块，记录配置及缺失输入 |

3. 实际改动 `docs/` 后，从根目录运行 `python -B tools/check_docs.py` 和 `python -B tools/verification/check_docs_facts.py`。遇到过期生成物，先核对输入、刷新对应页再复跑。逐项记录退出码、警告和 `NOT CHECKED`；需要严格验收时按 BUILDING 选用 fresh configure 的 target 事实。完整构建等长任务遵守仓库的执行约定。
4. 在 `Docs impact` 填写受影响的表面、实际更新的合同路径及原因；仅做分析时标明待同步的路径。无合同影响时写“无需文档变更”并指出 diff 如何支持判断。验证结果归入 PR 的 Verification；只提供用户请求的字段。PR 模板位于 `.github/pull_request_template.md`。
