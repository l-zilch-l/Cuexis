# T-08 F135 Shared Owning Error 独立回归

状态：evidence

更新日期：2026-12-03

<!-- cuexis-meta
id: REPORT-stage-07-rr.t-08-f135-shared-owning-error
status: evidence
authority: none
date: 2026-12-03
-->

## 结论

- 精确红项定位：**成立**。`full/headless-shared-debug` 的 `cuexis_core_tests.exe` 在 F135 owning Error 用例原第 191 行得到 `0 > 0`，测试退出码 42；同一用例其余 13 个断言通过。原始记录见 `out/review/stage-07-rr/T-08/20261203/logs/full-headless-shared-debug.log:73-94,2321-2324` 和 `out/review/stage-07-rr/F135/20261203-independent/direct-headless-shared-debug.txt`。
- 模块边界根因：**成立**。测试 exe 依赖 `cuexis_core` DLL，并导入其 `Error` 复制构造和析构；exe 内的 `f135_allocation_probe.cpp` 只替换 exe 自己调用的 `operator new/delete`。DLL 自己链接 CRT，因而看不到 exe 的替换。`dumpbin`、导入/导出表和对象符号见 `module-boundary-summary.txt` 与 `module-*.txt`。
- 测试域修补：**成立**。MSVC Debug shared 使用进程级 `_CrtSetAllocHook` 观察并注入 exe/DLL 两侧分配；hook 的 `successCount` 记录被允许继续的分配请求。失败注入时统计为 `attempts=1/successes=0`，成功分配为 `attempts=1/successes=1`。
- Gibbs 反馈边界：**成立并已按拓扑收窄**。没有可靠跨模块观察器的 shared 拓扑（当前为 MSVC Release 以及非 Linux ELF/GNU/Clang 支持分支）才会显式 `SKIP` 三项计数型零分配/OOM 用例；`attempts==0` 不被当作 DLL 零分配证据。Linux ELF shared 已由独立校准证明可使用可执行文件的全局 `operator new/delete` 拦截 DSO 分配，因此不进入该 `SKIP` 分支。所有 shared 拓扑仍先独立断言 owning-copy 的 code/message 缓冲区地址分离；只有可信观察器存在时才另断言分配计数。
- 复制地址与分配计数：**分别成立**。owning copy 在所有配置先断言 code/message 的缓冲区地址分离；只有可信观察器存在时，才另断言 `attempts > 0`。Debug shared 与 static 的地址检查和计数检查都通过。
- 配置覆盖：**本切片成立**。default static、default shared、candidate static、candidate shared 四个 Debug 配置均为 F135 `49 assertions / 6 test cases` 通过，完整 core suite 为 `2656 assertions / 42 test cases` 通过。Release static 为同样全通过；Release shared 为 `3 passed / 3 explicitly skipped / 31 assertions passed`，完整 core suite 为 `39 passed / 3 skipped / 2638 assertions passed`。三个 CMake 配置的 owning Error focused CTest 均为 `1/1 passed`。
- T-08 总体：**仍为部分成立**。本报告只关闭 F135 owning Error 的 shared/release 运行红项，不关闭 T-08 的完整矩阵重跑、reference-host 最终回执、候选共享主树构建或其他门禁缺口。

## 范围与方法

读取 [T-08 卡](../../../../stage_plans/completed/stage-07-rr/tasks/T-08.md)、[F135 用例](../../../../../tests/core/f135_interned_error_tests.cpp)、[测试探针声明](../../../../../tests/support/f135_allocation_probe.hpp)、[测试探针实现](../../../../../tests/support/f135_allocation_probe.cpp)和[core 测试接线](../../../../../tests/core/CMakeLists.txt)。本 checkpoint 的可审查摘要见[evidence manifest](../evidence/t-08/2026-12-03/manifest.txt)。以 2026-12-03 的原始 shared Debug 红项为起点，先用现有二进制复现，再分解 exe/DLL 的分配符号与导入导出边界。

最终快照为 HEAD `ef9793d78f293b95f7ee0a681e3adcce898d5f22`，工作树仍有其他并行修改。补丁只改 `tests/core`、`tests/support` 和三份审查文档；没有修改产品源码、公共头、安装面或 `out/build/**`。所有新构建与日志均在 `out/review/stage-07-rr/F135/20261203-independent/` 下完成。candidate shared 的原生测试 exe 缺失，因此使用现有 candidate DLL/import library 与当前测试源定向重链；产品 DLL 未重建或改写。

## 执行记录

```text
HEAD=ef9793d78f293b95f7ee0a681e3adcce898d5f22

final test-source SHA-256
  A9F0333E66FB7BA5EBEECEB83BF9109C999BD34D210BB3EFF6EDDCA03E51E902  tests/core/CMakeLists.txt
  EDA8100AD7224713C4D0AAA5D7EAA604002AC8A31EBE455E2614C23EBEA16ECE  tests/core/f135_interned_error_tests.cpp
  82B9654153805E8B28BC0EAB6BCE6A1DC4E43D046E71C8AD65BD927C21764BA2  tests/support/f135_allocation_probe.hpp
  584DDC90781614B78C5E7E7FFCD589F22B6C92221CB1BEB391EF3E8182EB0403  tests/support/f135_allocation_probe.cpp

original shared direct run
  exe=out/build/headless-shared-debug/bin/cuexis_core_tests.exe
  result: exit=42; line 191 CHECK(attempts > 0); expansion 0 > 0

module boundary
  final shared test executables depend on cuexis_core default/candidate DLLs
  default/candidate DLL exports and exe imports include Error copy constructor/destructor
  probe object defines operator new/delete; DLL uses its own CRT allocation entry points
  logs: module-boundary-summary.txt, module-*.txt, final5-module-boundary.txt

hook semantics
  successful allocation: attempts=1, successes=1
  injected failure:      attempts=1, successes=0

Debug configurations
  default static:    F135 49 assertions / 6 cases passed; core 2656 assertions / 42 cases passed
  default shared:    F135 49 assertions / 6 cases passed; core 2656 assertions / 42 cases passed
  candidate static:  F135 49 assertions / 6 cases passed; core 2656 assertions / 42 cases passed
  candidate shared:  F135 49 assertions / 6 cases passed; core 2656 assertions / 42 cases passed

Release configurations
  release static:    F135 49 assertions / 6 cases passed; core 2656 assertions / 42 cases passed
  release shared:    3 passed / 3 explicitly skipped, 31 assertions passed; core 39 passed / 3 skipped
  release shared owning copy: code and message buffer identities differ; fallback boundary true
  release shared count-dependent zero/OOM cases: SKIP; attempts=0 is not used as DLL evidence

focused Catch/CTest
  cmake-debug-shared: owning Error 1/1 passed
  cmake-release:      owning Error 1/1 passed
  cmake-release-static: owning Error 1/1 passed

format and patch gates
  clang-format --dry-run --Werror: exit 0
  git diff --check: exit 0
```

## 结果与证据

| 结论 | 证据 | 状态 |
| --- | --- | --- |
| 原始失败断言是 shared owning Error 的 `attempts > 0`，不是 Error 内容或 ABI 断言 | `out/review/stage-07-rr/T-08/20261203/logs/full-headless-shared-debug.log:73-94,2321-2324`；`direct-headless-shared-debug.txt` | 成立 |
| EXE/DLL 的 new/delete 观测边界已由依赖、导入/导出表和对象符号共同定位 | `module-boundary-summary.txt`；`module-*.txt`；`final5-module-boundary.txt` | 成立 |
| Debug shared 通过 process-wide CRT hook 观察 exe/DLL 两侧；成功与失败计数的 caller 语义一致 | `tests/support/f135_allocation_probe.cpp`；`final5-cmake-debug-shared-f135-success.txt` | 成立 |
| owning copy 在所有配置分别断言缓冲区身份与可信分配计数 | `tests/core/f135_interned_error_tests.cpp`；六个 `final5-*-f135-success.txt` | 成立 |
| no-hook shared 不再把本地 `attempts==0` 冒充 DLL 零分配证据；计数型用例显式跳过 | `final5-release-f135-success.txt`；`final5-release-all.txt` | 成立 |
| 四 Debug、Release static 与本切片 Release owning copy 有可重复运行回执 | 六个 `final5-*-all.txt`；三个 `final5-ctest-*` | 成立（本切片） |
| 当前补丁未修改产品源码、公共头或安装面 | `git status --short` 限定到本次四个测试文件；独立证据目录 | 成立 |

最终测试源码与产物哈希已绑定在 `out/review/stage-07-rr/F135/20261203-independent/final5-manifest.txt`。关键产物如下：

```text
5BA227BDE3547E65743E35D7703860019870CCC6A228C5BCB7B70441E3792AF9  cmake-debug-shared/bin/cuexis_core_tests.exe
C7B1AEB5F0D4BD3172BC51CDFA2BEDDEAD178E4F3F4F3E4885E0EC7381DB5CDB  cmake-debug-shared/bin/cuexis_core-0.10d.dll
0074AA1A59260A3B947CAC4E4A79F807D75F76628565569980BA1E15F0B5E2DA  cmake-release/bin/cuexis_core_tests.exe
1915F74D234DB6730F60C4F0BBA694CE9EBE01C00A920F7F2E43D94FCD5EC719  cmake-release/bin/cuexis_core-0.10.dll
47458125D5790D66E57DF39EAAD8393AE1C1B352F376AA31CC0FD1CB5F6CE873  cmake-release-static/bin/cuexis_core_tests.exe
7DE00A81F6B153D5D9FD916C875BE07FE5E02B65021DE16A59D9064D87BE7B8F  build-default-static/cuexis_core_tests.exe
F0A038A7AE5E8EA98BFB9592BBB0EA12F2A91791A2CA8080B0C40503D6EB38C7  build-default-shared/cuexis_core_tests.exe
0BB40489EEF814E3C4A855169593091433462619CD0DC97DEC1BDA7108C8E16B  build-candidate-static/cuexis_core_tests.exe
5E29FE07123BCFEA33DD4355BEA9D2396C41732FE582CE1CA0C7D3A662ED224F  build-candidate-shared/cuexis_core_tests.exe
```

输入 shared 产品同样绑定到 manifest：default DLL `7B040326DB19C381CEC897760400C21D42E29F7617D76C871C1C10E4CD447245`，candidate DLL `E587DF2F05455FB917F05E5CC4E5A76139BA0545AB5F50C67A42519FA946E261`。独立原始记录根目录为 `out/review/stage-07-rr/F135/20261203-independent`。

## 限制与未做

- 本报告没有重跑 T-08 全量矩阵、完整 CTest 或 hosted Linux/MinGW shared 矩阵；没有把六配置 F135/core 切片通过扩大成 T-08 或阶段级完成。
- 无可靠观察器的 shared 拓扑（当前为 MSVC Release 以及非 Linux ELF/GNU/Clang 支持分支）的计数型零分配与 sustained-OOM 用例被显式跳过。该拓扑只提供 owning-copy 的缓冲区身份证据和本地探针自检，不提供 DLL 全路径零分配证明；零分配证据来自 static 全链接观察、MSVC Debug shared 的进程级 hook，以及 Linux ELF shared 的全局替换校准。
- CRT hook 的成功数语义是“hook 允许继续的分配请求”；探针注入失败时不会增加成功数。它不声称能观测回调之后的自然堆耗尽。
- 非 MSVC/Linux ELF shared 分支已在本机 WSL 以 GCC 15.2.0 与 Clang 21.1.8 的 Debug/Release、隐藏可见性校准中执行；该校准验证可执行文件导出的 `operator new/delete` 可拦截 DSO 的 owning copy 和失败注入，但不替代 Linux shared 的完整项目 CTest。
- candidate-shared-debug 的原生 `cuexis_core_tests.exe` 缺失，独立 exe 由现有 candidate DLL/import library 和当前测试源定向链接；该事实已明确保留，不冒充候选 shared 全量构建回执。
- 测试源码仍处于共享未提交工作树，后续并行改动可能改变快照；本报告绑定到所列 HEAD、四个源码哈希和产物哈希。
- `cuexis_format_check` 未在 headless 独立配置注册；已直接对三个修改的 C++ 文件执行 clang-format 检查，并对四个修改文件执行 `git diff --check`。

## 对登记册与合同的影响

本报告只增加 F135 owning Error 的独立运行证据，不修改 `findings.md`、HANDOFF、CURRENT_STATUS、T-08 卡或任何合同。F135 的运行覆盖可由 owner 汇总时采用；T-08 其余必需补证仍以现有独立复核底稿为准。没有产品 API/ABI、安装面、wire 或预算常量变化。
## 2026-12-03 04:21 当前采用边界：final7 与 Linux ELF shared

本节是当前采用边界。前文 `final5` 数字保留为历史快照，不再作为当前源码哈希。

### final7 Windows 回执

最终测试源码哈希为：

```text
A9F0333E66FB7BA5EBEECEB83BF9109C999BD34D210BB3EFF6EDDCA03E51E902  tests/core/CMakeLists.txt
DF7158B4C3D3208023EB5EFFFD81F56255B79AD414FCF487E1ED0B608F37D404  tests/core/f135_interned_error_tests.cpp
9B62DC474E5F1845DB4228EF5402936B5349136B7B414D2289D2D7913016F7DD  tests/support/f135_allocation_probe.hpp
584DDC90781614B78C5E7E7FFCD589F22B6C92221CB1BEB391EF3E8182EB0403  tests/support/f135_allocation_probe.cpp
```

`final7-*` 回执绑定这些源码：default/candidate static、default/candidate shared Debug，以及 Release static 的 F135 均为 `49 assertions / 6 test cases` 通过，完整 core suite 为 `2656 assertions / 42 test cases` 通过。Release shared 的 F135 为 `3 passed / 3 explicitly skipped / 31 assertions passed`，完整 core suite 为 `39 passed / 3 skipped / 2638 assertions passed`。三个 owning Error focused CTest 均为 `1/1 passed`。源码、日志、格式门禁和七个测试产物的 sha256 已写入 `out/review/stage-07-rr/F135/20261203-independent/final7-manifest.txt`。

本次独立格式门禁为 `clang-format --dry-run --Werror` 退出 0，`git diff --check` 退出 0。

### Linux ELF shared 观测

当前探测头在 `__linux__ && __ELF__` 的 GCC/Clang shared 分支将 `CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED` 置为 1，因此 `hasReliableAllocationObserver()` 为真，三项计数型用例不进入 shared `SKIP`。独立校准使用实际的 `tests/support/f135_allocation_probe.cpp` 和带 `new/delete` 的隐藏可见性 DSO，在 WSL Linux 上以 GCC 15.2.0、Clang 21.1.8、Debug/Release 四组编译运行，全部得到：

```text
reliable_macro=1 copy_attempts=3 copy_successes=3 zero_attempts=0 failed=1 failed_attempts=1 failed_successes=0
```

`readelf --dyn-syms` 同时确认 exe 的动态符号表导出 `_Znwm/_Znam` 及其 nothrow 变体。证据目录为 `out/review/stage-07-rr/F135/20261203-linux-shared/probe-calibration/`，复跑脚本为同目录的 `build-and-run-calibration.sh`。

该结论只覆盖可替换全局 `operator new/delete` 路径。它证明 Linux ELF shared 下 DSO 的 owning-copy 分配和失败注入可被 exe 观察，不证明任意直接 `malloc`、私有分配器或未支持 shared 拓扑；后者仍按无可靠观察器路径保留 `SKIP` 和缓冲区身份回退。

### 当前边界

`final-freeze` 中的 F135 源码仍是早先 `EDA8100A.../82B96541...` 快照；它不是 `final7` 的 `DF7158B4.../9B62DC47...` 源码。因此 final7 是当前 F135 切片的独立回执，不能冒充 final-freeze 全量矩阵；同理，final-freeze 中其他测试的全绿也不能代替 current final7。共享 Product DLL 仍以 `final7-manifest.txt` 列出的现有测试产物和输入为边界，没有重建或改写产品库。
### 后续 RPA F135 源码边界

当前工作树的 `tests/rpa/f135_owner_channel_error_tests.cpp` 已在 04:13 增加跨模块控制断言，其 sha256 为 `6CFB263ADE4811173513F9DC6EB0660EFBEC763E5BDBA1254DCCD2853F1FDB82`；final-freeze 仍保留旧值 `C7A2DAC8...`。已用 04:20 重建的 `out/build/candidate-shared-debug/bin/cuexis_execution_host_tests.exe`（sha256 `8112310F...`）直接运行该单项，得到 `All tests passed (40 assertions in 1 test case)`，日志在 `out/review/stage-07-rr/F135/20261203-independent/current-rpa-f135-candidate-shared.txt`。

同时，当前 `tests/rpa/r3_seek_matrix_tests.hpp` 为 `048B87EA...`，final-freeze 为 `CF624CA0...`；当前版本仅增加失败诊断。任何绑定 final-freeze 的 R3/full 结果都不能冒充当前工作树结果，需在最终快照后重跑。该 focused RPA 回执也不扩大为全量矩阵结论。