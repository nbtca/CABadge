# 生成资源基线

实际编译使用入库的字形、Logo 和 RGB565 壁纸，不在构建固件时重新生成。[SHA-256 清单](asset_baseline.json)锁定这三个已确认的产物。宿主检查不依赖字体或 Pillow；对生成的 C 源码只忽略 LF/CRLF 差别，二进制壁纸按原始字节检查。

在仓库根目录验证入库资源：

```text
python firmware-v7/tests/host/test_generated_assets.py
```

需要重生成时，按[构建说明](../docs/BUILD.md)恢复固定版本依赖，再输出到独立目录，避免覆盖入库资源：

```text
python firmware-v7/generate_assets.py --output-dir ./outputs/asset-review
python firmware-v7/tests/host/test_generated_assets.py --root ./outputs/asset-review
```

仅固定 Pillow 版本不能保证不同系统产生完全相同的位图。对比命令只报告差异，不改动任何文件。需要更新资源时先在实板确认受影响的字形或图片，再一起提交产物和对应的 SHA-256。计算 `ui/assets.c` 的哈希时用 LF 换行。
