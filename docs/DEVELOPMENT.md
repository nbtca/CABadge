# 开发分支与构建变体

公开源码、正式固件附件、测试附件、PCB 和外壳分别选择版本，统一入口见[项目版本表](../README.md#版本与资料对应)。本地 7.9.25 / m1ngsama 属于未发布开发工作，不随仓库结构整理合入公开固件。

## 任务隔离

开始修改前查看 `git status`。一个任务使用一个分支；同时修改不同任务时使用独立工作树。当前项目内 `.worktrees/` 已忽略，可在原仓库执行：

```powershell
git worktree add .worktrees/my-task -b codex/my-task main
```

工作树不复制原目录未提交的修改。需要保留的本地工作先保留在其原分支和工作目录，不通过清空工作区来获得“干净”。提交时明确列出本任务文件，核对暂存差异后提交。构建缓存默认放在当前用户目录的 `.cache/cabadge`；需要其它位置可设置 `CABADGE_BUILD_ROOT`。

## 源码快照与换行

根目录 .gitattributes 统一源码和文档为 LF，Windows 批处理脚本工作区保留 CRLF，受指纹校验的硬件文件和二进制不转换。不要为了换行整理重打旧的发布包。

应用目录是便于移植的源码快照，不是整机代码的完整镜像。明确共享的实现由 [同步清单](../tools/repository/snapshot_contracts.json) 逐字节检查；例如 TimeTiles 主实现和地图的 miniz。地图 app_service.c 等移植适配层可以不同，清单中记录理由，不把整机功能强行拷入快照。

改动已有快照文件后，先核对差异，再运行以下命令更新清单里的文件大小和哈希（来源说明不变）。如需新增或移除条目，须单独确认清单范围，不由工具自动决定。

```powershell
python tools/repository/check_contracts.py
python tools/repository/refresh_app_manifests.py --write
python tools/repository/check_repository.py
```

## 通用与定制构建

固件版本仅在 [version.json](../firmware-v7/version.json) 定义。构建生成 C 头文件与 CMake 版本，并记录源码提交、是否有未提交修改、构建参数及输入指纹。

version 是当前构建嵌入的固件版本；reference_release 是已经发布的参考附件，分别记它的 GitHub 标签、附件内的固件版本、标签源码是否匹配附件。未发布且没有对应附件时用 null。历史 v1.3.0-rc.1 保持原样，其标签源码不对应固件附件，不要移动旧标签。

准备新 Release 时，在实际用于编译的干净源码提交上打新标签；发布说明同时列出标签、固件内版本、构建源码提交和文件 SHA-256。即使固件内版本相同，也要以构建记录里的实际源码提交区分不同构建。

```powershell
# 只读解析配置，不创建暂存、不编译
pwsh -NoProfile -File firmware-v7/usb_screen/build.ps1 -ConfigurationOnly

# 通用版本保持 Egger；定制构建必须命名，使用独立输出
pwsh -NoProfile -File firmware-v7/usb_screen/build.ps1 -BuildVariant m1ngsama -MemberName m1ngsama
```

姓名参数使用可打印 ASCII，禁止引号和反斜杠；较长姓名采用现有小号字和标签截断，实际完整性仍需目视确认。构建按工作树和变体隔离，每次使用全新暂存目录，保留此前构建证据，输出目录带配置及时间戳，不覆盖原通用或历史固件包。构建后先核对输出内的 `verification.json`，再按任务决定是否安排设备测试。

安装环境及普通构建见 [BUILD](BUILD.md)，发布门禁见[发布工具](../tools/release/README.md)。仓库自动检查不连接、烧录或验收实物；板端编译不能替代实板测试。
