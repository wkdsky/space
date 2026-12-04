# 海卫一 Triton V3 复现与复核

本包源工程为 V2，基准 GLB SHA-256 为 `4c42be6a2d4e74bd1c61a6c5d78149601861d8bc0c12bf4d49b99db1aa5ddb6f`。烘焙使用发行的 V2 图集、真实三角面、原始地貌元数据和 V2 烘焙中的冰分数函数。局部修改掩码按地貌域生成。原相机、评审图以及任何光照、阴影数据均不参与烘焙。

## 本地使用

下载并用桌面浏览器打开 Triton_Viewer.html。GLB、贴图、相机、着色器均内嵌。鼠标拖动旋转，滚轮缩放。从选择框选择入口、鞍口或盲测位置，可切换纯底色，亦可对照两种阴影采样。五张主审图在 previews/ 下；V2 与 V3 子目录各保存按相机命名的原分辨率直出 PNG。

## 完整重建

从 V3 解包根目录运行下列命令。参数依次为已解包的完整 V2 目录、新的输出目录和输出 ZIP 路径。V2 目录应含其原生源文件、scripts/、qa/、previews/ 及原底色。相机文件、工程记录和原图均依赖该基线。

```bash
python scripts/rebuild_v3.py ../Triton_V2 ../Triton_V3_Rebuilt ../Triton_V3_Rebuilt.zip
```

发布使用 Blender 4.3.2、Python 3.12、NumPy、SciPy、Matplotlib、Pillow、C++ 编译器、Mesa EGL/GLES3 与 Node.js。完整浏览器检查使用 Linux WebKitGTK 4.1、GTK3、XTEST 及 Xvfb 或 Xorg dummy 显示器。汉字图注使用 Noto Sans CJK。跨平台可直接单独运行下列解码检查；实际着色、像素读回与完整打包由上述环境执行。

```bash
python scripts/freeze_v3.py ../Triton_V2 .
python scripts/material_zones_v3.py ../Triton_V2 . qa
python scripts/pixel_scope_v3.py ../Triton_V2 . qa
```

## 证据口径

- patch_glb_v3.py 只替换原 V2 GLB 尾部 PNG 与两个长度字段。freeze_v3.py 独立读取两份二进制，比较四项访问器、几何数据块和整个 glTF 结构。
- native_v3.py 打开原 V2 的 Blender 工程，只换底色并打包，沿用 V2 的 FBX 导出选项。verify_native_v3.py 在独立 Blender 场景重新载入两版 BLEND 与 FBX，逐角检查几何、着色法线及 UV。interchange_check.py 回读三种格式。
- qa/v2_reference/ 内为冻结的 V2 CSV、地标、相机及工程 JSON 原件。交付根目录的 V3 版本换用了本次的 GLB 哈希。沿线点位和原几何测量可以逐字节对照。
- Texture_Update_Mask.png 为事前允许更新域。Texture_Changed_Pixels.png 为 V2 和 V3 底色实际出现差异的像素。V2_Cap_Protection.png 包含光学冰缘、南冠及邻域扩色。pixel_scope_v3.py 从最终发布的嵌图重算差分并比较两类掩码。
- material_zones_v3.py 分析真实曲面点的色彩与相机视野；screen_zone_review.py 独立在渲染像素内检测可见见证域。前者报告线性 Y 与 CIELAB L*，后者的屏幕亮度按其表内定义使用编码码值。不同的分区口径与度量分别记录。
- render_v3.py 沿用 V2 的相机、着色器及抗锯齿设置，以真实三角面绘制。查看器由 Node 验证事件与矩阵、EGL 读取帧缓冲，并在 WebKitGTK 中实际打开 file:// 文件，检查鼠标和按钮操作。
- SHA256SUMS.txt 覆盖包内除清单自身以外的全部文件。可在解包根目录执行 `sha256sum -c SHA256SUMS.txt`。
