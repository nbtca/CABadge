# 参与贡献 CABadge

欢迎提交文档更正、实板测试记录、固件或硬件改动。先看[开发约定](docs/DEVELOPMENT.md)和[构建说明](docs/BUILD.md)，不确定范围时先开 [Issue](https://github.com/nbtca/CABadge/issues)。

1. **报告问题**：写明固件版本、PCB 修订、复现步骤和预期结果。日志或照片请先去掉密码、设备凭据及个人信息。安全漏洞按[安全说明](SECURITY.md)报告，不在 Issues 贴细节。
2. **提交改动**：从 main 开独立分支，小步提交。硬件资料标明版本与验证范围；区分宿主检查、完整编译和实板实测。
3. **提交前检查**：从仓库根目录运行以下命令，在 PR 里注明结果和没有验证的项目。若调整现有文档路径，保留原有引用和锚点。

    ```sh
    python tools/repository/check_repository.py
    python tools/repository/test_repository.py
    ```
