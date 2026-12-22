# A · 资源包接口 v1.0

## 启动与交接

在仓库根目录用 `python -m modules.resource_center.app` 启动。浏览器打开 `http://127.0.0.1:5051/`。双击模块内的 `start.bat` 应有相同效果。页面导出文件名 `qiye-resources.zip`。整合端消费 ZIP，模块内部网页路由由 A 决定。

以下约定对应 [resource.schema.json](../contracts/resource.schema.json) 和 [最小清单](../contracts/examples/manifest.json)。清单用 UTF-8，文件路径区分大小写，分隔符为正斜杠。包根直接包含清单，不能多套一层目录。

```text
manifest.json
images/demo.png
qiye/pet/format.json       可选角色的说明
qiye/pet/LICENSE.txt
qiye/pet/SOURCE.txt
qiye/pet/idle/00.rgba      其余五组规则相同
```

| 清单字段 | 定义 |
| --- | --- |
| version、name | 固定字符串 `1.0`，包名 1 至 32 字符 |
| theme | background、foreground、accent，均为 `#RRGGBB` |
| gallery | 至少一张，按播放顺序排列且路径唯一。仅 `images/` 下的 PNG，文件主名 1 至 48 位小写字母、数字、下划线或短横线 |
| wallpaper | 必须是 gallery 中的一条路径。所有图片均为 480 × 320 RGB PNG |
| pet | 无角色填 null。有角色填 `qiye/pet`，同时提供完整六组资源 |
| toolbox | meals 与 slips 均为去重字符串数组，每项 1 至 32 字符。两项都要提供，可为空 |

### A05 预览坐标

按 480 × 320 画布左上角计，位置和尺寸单位都是像素。布局对照 `firmware/QiyeHome/ExperimentUI.h::homePage()`、统一底栏及正式渲染 `voice-desk.png`、`voice-empty.png`；封面裁切见 `AlbumView.h::clockBackground()`。示例时间、任务和角色可以用占位内容。

| 区域 | 左上角 | 宽 × 高 | 预览方式 |
| --- | --- | --- | --- |
| 顶栏 | 17, 17 起 | — | 橙色竖条、QIYE 字标、工具箱（signal 色）、日期（muted，右对齐）；电脑状态仅在线时显示 |
| 时钟卡 | 16, 58 | 204 × 188 | 圆角 20，固定深色底 `#242422`。封面居中铺满裁切（缩放 152/256、不透明度 115/255）；时间 58 px、冒号橙色；待办按钮白字；已附加角色时显示奶蛙待机首帧 |
| 提醒卡 | 232, 58 | 232 × 88 | 圆角 18、1 px line 描边；示例提醒时间与标题；无提醒时显示“暂无提醒 / 添加定时任务” |
| 专注卡 | 232, 158 | 232 × 88 | 圆角 18、1 px line 描边；未开始状态显示时长、任务和“开始”按钮 |
| 底栏 | 0, 262 | 480 × 58 | 白底；桌面 / 任务 / 工作台 / 助手四入口，桌面浅色选中，助手为深色主按钮 |

相册展示完整的 3∶2 图片。时钟卡的二次裁切仅用于首页显示。无需把布局、裁切矩形或叠加元素写入清单。
预览只演示有/无提醒的静态占位；电脑在线状态、运行中/暂停中的专注、角色动画和其他入口由固件与整合端确认。

### 角色兼容

读取项目已有的 `firmware/assets/pet/naifrog/TF卡资源/qiye/pet/` 或用户选择的同格式目录。只读，不能修改原目录。`format.json` 使用 width=96、height=104、format=BGRA8888、bytesPerFrame=39936、frameMilliseconds=250、maxFramesPerState=60。states 顺序为 idle、task、focus、listening、thinking、speaking。

每组 1 至 60 帧，从 `00.rgba` 连续编号，扩展名虽为 rgba，实际字节顺序为蓝、绿、红、透明度。预览时正确转换通道，导出时保留原始字节。仅复制三份说明文件与规定帧。手头没有合法素材时用合成小样本测试，不能冒充实机效果。

ZIP 是电脑端交接格式，设备当前的角色目录与传输协议保持不变。
