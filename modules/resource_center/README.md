# A · 资源管理中心（第一轮 #1）

在浏览器里整理照片、预览栖页首页，导出可被整合端消费的 `qiye-resources.zip`。
本目录是组员 A 的全部实现，只依赖 Python 3.10+、Flask、Pillow 和原生前端，离线运行。

- 任务：[TASKS.md](TASKS.md) · 接口：[INTERFACE.md](INTERFACE.md) · 约定：[AGENTS.md](AGENTS.md) · 验收：[ACCEPTANCE.md](ACCEPTANCE.md)
- 范围：第一轮 A01–A05 + 最小包导出（#1）；第二轮 A08 导入、A06 角色、A07 工具箱（#2）。A09 双布局为选做，暂未实现。

## 启动

在**仓库根目录**执行：

```powershell
python -m pip install -r modules/contracts/requirements.txt -r modules/resource_center/requirements.txt
python -m modules.resource_center.app
```

浏览器打开 <http://127.0.0.1:5051/>。Windows 上也可以直接双击 `modules/resource_center/start.bat`：
脚本从自身目录往上两级定位仓库根目录，缺 Python 或缺依赖时会打印对应的安装命令，不会静默失败。

服务只绑定 `127.0.0.1:5051`，`debug=False`，不访问任何外部服务；页面、样式、脚本全部本地。

## 页面怎么用

1. **添加图片**：拖拽或点击上传 PNG/JPEG，可多选。上传的是只读副本，用户原文件不会被改动。
2. **调整裁剪框**：在列表里选中一张图，拖动橙色框或拉「裁剪范围」滑块；框始终是 3∶2，方向键可微调（Shift 加速），「重置为居中最大」回到默认。
3. **排序 / 壁纸 / 移除**：上移下移决定相册播放顺序；「设为壁纸」决定首页封面；移除当前壁纸会自动选用剩余第一张。
4. **主题与包名**：背景、前景、强调三色即时刷新预览；包名 1–32 字符。
5. **首页预览**：480 × 320，可切换「页面预览」（CSS 实时）和「服务端渲染」（Pillow 出图，两者共用同一套坐标）。
6. **相册轮播**：显示完整 480 × 320 图片，播放每 10 秒切换，与实机相册一致。
7. **导出资源包**：写到 `out/qiye-resources.zip`，页面同时给出清单 JSON、文件数和可直接复制的自测命令。

## 自测

```powershell
python modules/contracts/check.py resource modules/resource_center/out/qiye-resources.zip
python -m unittest discover -s modules/resource_center/tests
```

预期：`PASS resource: N files`（N = 1 份清单 + 相册图片数，含角色时再加 3 份说明 + 帧数），单元测试 78 项全部通过。
`tests/` 里的素材全部由 `tests/synthetic.py` 现场合成，不含个人照片或第三方素材。

## 目录

```
app.py                 Flask 入口与路由（python -m modules.resource_center.app）
image_processor.py     A02：EXIF 转向、3∶2 裁剪、480×320 RGB PNG、透明填色、中文报错
resource_manager.py    A03/A04：工作副本、排序、壁纸、主题；最小包生成与导出前自查
preview.py             A05：服务端 Pillow 首页预览
pet.py                 A06：角色目录校验、BGRA→RGBA 通道转换、只读复制
layout.py              预览坐标与主题派生色的唯一来源，前后端共用
templates/ static/     原生 HTML/CSS/JS 页面
tests/                 78 项自测，含公共 check.py 与 desk_pack.py 适配用例
start.bat              Windows 双击启动
out/                   运行产物（已在 .gitignore 中，不提交）
  uploads/             上传文件的只读副本
  processed/           裁剪转换后的 480×320 RGB PNG
  work/project.json    工作副本，重启后接着改
  pet/                 角色工作副本（内置奶蛙/自定义目录/导入）
  qiye-resources.zip   交接给整合端的资源包
```

## 与任务的对应

| 任务 | 落点 | 说明 |
| --- | --- | --- |
| A01 | `app.py`、`templates/`、`static/`、`requirements.txt`、`start.bat`、本文件 | 启动脚本自定位仓库根目录，缺依赖给出安装命令 |
| A02 | `image_processor.py` | `ImageOps.exif_transpose` 真正旋转像素；裁剪框以宽反算高保证 3∶2；LANCZOS 缩到 480×320；透明区域按主题背景合成后转 RGB；错误全部中文 |
| A03 | `resource_manager.py` + 列表 UI | 多图导入、上移下移、移除、指定壁纸、相册轮播；移除当前壁纸回落到剩余第一张；无图片时导出提示先添加 |
| A04 | `resource_manager.set_theme` + 主题 UI | 三色可编辑，前端先本地刷新再落库；背景色变化会重算所有含透明区域的导出图 |
| A05 | `layout.py`、`preview.py`、`static/app.js` | 时钟卡 (16,58,204,188)、提醒卡 (232,58,232,88)、专注卡 (232,158,232,88)；封面只在时钟卡内等比铺满居中裁切，不透明度 115/255≈45% |
| 最小包 | `resource_manager.export` | `pet: null`，`toolbox.meals/slips` 为空数组；包根直接放清单；导出前按 `resource.schema.json` 自查 |

## 几处关键设计选择

1. **坐标只有一份。** `layout.py` 同时喂给服务端 Pillow 预览和前端 CSS 预览，数值对齐
   `firmware/QiyeHome/ExperimentUI.h::homePage()` 与 `AlbumView.h::clockBackground()`，
   包括封面缩放 `152/256`、不透明度 `115/255`、主题派生色的 `lv_color_mix` 权重。
   两套预览不会各画各的。
2. **数字按固件行盒定位。** `qiye_digits` 字号 54 但 `line_height` 只有 41。
   若按字体 ascent 落笔，时间会比实机低一截并压到角色占位上；预览改为把墨迹垂直居中放进 41px 行盒，
   `tests/test_preview.py` 有像素级回归用例守住这一点。
3. **导出图和预览图彻底分离。** 遮罩、时间、角色、卡片文字只画在预览层；
   `processed/` 和 ZIP 里永远是纯图，测试直接比对导出图与「裁剪+缩放」的像素结果。
4. **透明填色跟着背景走。** 透明区域填的是主题背景色，所以改背景色会重算全部导出图，
   避免预览和 ZIP 不一致。
5. **导出前自查。** 先用公共 `resource.schema.json` 校验清单，再逐张核对 PNG 的尺寸和模式，
   最后原子替换 ZIP；不合格不会产出半成品包。

## 已知边界

- 首页上的时间、提醒、专注、角色都是占位内容，不写入清单，也不烘焙进 PNG。
- 主题对比度由用户掌握：背景色和前景色都选深色时，派生出的卡片底色也偏深，文字会难读——这与实机 `render()` 的派生规则一致，页面不做额外纠正。
- 服务端预览的中文取自系统字体（Windows 微软雅黑 / macOS 苹方 / Linux Noto Sans CJK），找不到时退回 Pillow 默认字体，字形会变但不影响导出图。
- 无开发板，本轮只做了电脑端预览与公共检查，实机翻页由整合人验收。

## 第二轮功能（#2）

- **A08 导入与往返**：`导入资源包` 选择之前导出的 `qiye-resources.zip`，按清单读取，保留相册顺序、壁纸、主题、角色与工具箱。
  导入先做完整校验（schema、文件集精确匹配、越界/重复/未声明路径拒绝、逐张 PNG 规格、角色帧格式），**全部通过后才替换工作副本**；
  无效包保留旧内容并给出中文错误。导入后的图片可再次裁剪、改主题、再导出，清单与字节级往返一致。
- **A06 角色**：`使用内置奶蛙` 读取仓库 `firmware/assets/pet/naifrog/TF卡资源/qiye/pet/`，或 `选择角色目录` 上传同格式目录。
  六组动作（待机/任务/专注/聆听/思考/说话）标签切换，按 250ms/帧播放预览；预览把 BGRA8888 正确转成 RGBA，
  导出时**原样保留帧字节、LICENSE、SOURCE 与 format.json**，源目录只读。无角色时完整流程仍可用，`pet` 填 null。
- **A07 工具箱**：餐饮选项与签文两列，支持新增、编辑、上移/下移、删除；每项 1–32 字符、自动去重，空列表表示使用设备默认值。
- **A09**（选做）双预览布局暂未实现。

## 评审反馈修复（本轮）

1. **导出竞态**：前端用 `inflight` 集合跟踪所有写操作，主题色改动有 220ms 防抖；点导出时先 `flushPending()`
   等待防抖与在途请求落库，再生成资源包，杜绝「改了颜色立刻导出却用旧值」。
2. **旧结果残留**：任何内容变化（`applyState`）或导出失败都会 `invalidateExport()`，立即隐藏旧下载链接、清单与自测命令。
3. **start.bat CRLF**：改为 Windows CRLF 换行、无 BOM，解压后双击可正常启动（`tests/test_start_bat.py` 守住）。
4. **裁剪刷新**：裁剪提交后走 `renderAll()`，页面预览与服务端渲染预览同时刷新；图片接口加 `Cache-Control: no-store`。
5. **日期换行**：预览按钮统一 `white-space: nowrap`，日期右对齐贴边（对齐固件 `dateText` 右对齐、无内边距），不再意外换行。
6. **预览一致性**：服务端日期改为右贴边绘制，与固件 `button()` 内右对齐标签一致；其余坐标/派生色本就共用 `layout.py`。

浏览器回归（Playwright）16 项全过：导出用最新主题色、旧链接/清单失效、日期单行、裁剪后服务端预览刷新、
奶蛙加载与随包导出、工具箱导出、导入往返清单/文件集/字节一致、无页面 JS 报错。
