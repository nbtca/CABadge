# CABadge 仓库维护入口

- 开发与构建：[开发约定](docs/DEVELOPMENT.md)、[构建说明](docs/BUILD.md)、[固件交接](firmware-v7/HANDOFF.md)。使用独立分支或工作树，保留他人的未提交修改。工具目录可通过 `CABADGE_BUILD_ROOT` 设置；机器专属路径不写入公共仓库。
- 实板检查及记录：[硬件验证约定](docs/hardware/VALIDATION.md)、[首板测试记录](docs/hardware/首板测试记录.md)。历史失败保留；宿主测试和编译不等于实板通过。
- 发布：[发布说明](docs/REPRODUCE.md)；用 `tools/release/prepare.py` 校验来源和产物，保留已发布标签与历史包。
