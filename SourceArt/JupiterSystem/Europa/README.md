# Jump to Space · 木卫二 Europa V2

本包的物理基准是已验收的 V1 GLB。交付模型使用 Y-up、米制，球心位于原点。Blender 源文件采用 +Z 北极、+X 正面。发布文件 `SM_Europa.glb` 的 SHA-256 为 `a57d2514eb45abc54420bc4a2cd79a32b828c1c7c4e87abb0039424c7c5ec459`。

## 查看与复核

- 下载并在浏览器打开 `Europa_viewer.html`，模型与轨道静态帧均内嵌于页面。拖动旋转、滚轮缩放，菜单含 22 个原机位和 6 个新步行机位。状态区提示当前渲染方式。若下载预览限制脚本，请在本地浏览器打开该 HTML。
- `Europa_validation_report.md` 顶部提供两版的三个冻结访问器哈希。机器版报告含见证面及点位、区域坡度上界、纹素密度分位数和浏览器实测。外发的 `Europa_landmarks.json` 是 V1 原件，保留原 SHA 字段。V2 的绑定见本报告与 `Europa_camera_rig.json`。
- `renders` 下有 28 张完整相机视野的成片及 17 张对照或标注图。以 `Europa_Orbit_V1_V2`、`Europa_Walk_V1_V2`、`Europa_Chaos_V1_V2`、`Europa_New_Walk_Stations` 开始阅图可依次看到轨道、原步行位、混沌区与新路线。两张 `1p70m_V1_V2` 对照的每半幅均为原生 1280 × 800。两坪、四喷口的虚线是验收图上的边界标注。
- `review_data` 包含逐面、逐弧段和截面 CSV，以及渲染、浏览器和源格式凭证。 `uv_allocation_comparison.json` 与 `walk_texel_density_samples.csv` 记录全球至单面命中两种尺度。浏览器证据截图与 Cycles 成片分目录存放。
- 从包根目录执行 `sha256sum -c SHA256SUMS.txt` 可检查全部其他负载文件。清单本身由 ZIP 的 CRC 校验覆盖。

## 重新生成模型与独立验证

脚本使用 Python 3、NumPy、SciPy、Pillow 与 Blender 4.3.2。图版使用 Noto Sans CJK 和 Open Sans。从包根目录执行以下命令，将 V1ROOT 替换为已解压 V1 包中含原 GLB、原 .blend 和相机 rig 的目录。选择新的临时文件夹保存输出。

```sh
V1ROOT=/absolute/path/to/unpacked/Europa_V1
JOBSROOT=$(mktemp -d)
TRIAL="$JOBSROOT/out"
mkdir -p "$TRIAL/review_data"
export OPENBLAS_NUM_THREADS=1
cp "$V1ROOT/Europa_landmarks.json" "$TRIAL/"
python scripts/build_v2_atlas.py --v1 "$V1ROOT" --design scripts/design.json --out "$TRIAL"
python scripts/bind_rig.py "$V1ROOT" "$TRIAL" scripts/design.json
python scripts/validate_mesh.py --out "$TRIAL" --design scripts/design.json
python scripts/compare_density.py "$V1ROOT" "$TRIAL" scripts/design.json
python scripts/uv_continuous_clearance.py --out "$TRIAL"
python scripts/route_albedo_audit.py "$V1ROOT/SM_Europa.glb" "$TRIAL/SM_Europa.glb" "$TRIAL/review_data" "$TRIAL/review_data/route_albedo_audit.json"
PYTHONPATH=scripts python -c 'from pathlib import Path;from frozen_accessors import compare;import sys;print(compare(*map(Path,sys.argv[1:3])))' "$V1ROOT" "$TRIAL"
sha256sum "$TRIAL/SM_Europa.glb" "$TRIAL/T_Europa_BaseColor.png"
```

在发布环境的另一个新目录重跑制图，生成的 GLB、PNG 及图集分区 JSON 与包中这三份文件逐字节相同。要核对完整版相机原帧、标注、源格式和离线页，可在同一 shell 继续执行。

```sh
blender -b -t 3 --python-exit-code 5 --python scripts/scene_export.py -- "$TRIAL" "$V1ROOT"
blender -b -t 7 --python-exit-code 5 --python scripts/render_glb.py -- "$TRIAL"
python scripts/plates.py "$TRIAL"
python scripts/review_plates.py "$V1ROOT" "$TRIAL"
python scripts/vent_clearance_plates.py "$TRIAL" "$JOBSROOT/work/raw"
python scripts/provenance_v2.py "$V1ROOT" "$TRIAL"
python scripts/make_viewer_v2.py "$TRIAL" "$JOBSROOT/work/raw/front.png"
```

`review_data/viewer_qa.json` 记录实际使用的浏览器、离屏环境、文件选择、交互事件、像素摘要及独立 EGL 检查方法。 `scripts/release_report.py` 读取已完成的几何、UV、渲染、源格式及浏览器凭证，合并两套发布报告。图像与材质制作不需要任何在线服务。
