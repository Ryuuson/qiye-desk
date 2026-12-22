# 角色页面与 TF 资源

## 3.5B 实机资源

已有动画正常时无需重装。关机取卡，先备份已有资源。只替换下表对应目录或文件，保留便签和其他存档。

| 电脑上的内容 | FAT32 卡上的位置 | 用途 |
| --- | --- | --- |
| [完整奶蛙目录](assets/pet/naifrog/TF卡资源/qiye/pet) | `/qiye/pet/` | 六种基础动作及大笑、跑动、难过、睡眠，共十种 |
| [小屋背景](assets/room) | `/qiye/room/` | 白天和夜晚的两个 rgb565 文件 |
| [完整中文字库](assets/fonts/qiye_cn.qfont) | `/qiye/fonts/qiye_cn.qfont` | 动态中文显示，也可用资源包工具安装 |

USB「安装包中角色」和 `upload_pet.py --write` 只传六种基础动作，会备份后切换整个角色目录。需要十种动态动作时用读卡器复制完整目录。缺少的扩展动作使用内置静态图。不要把模拟器的单帧测试目录复制到实机。

## 早期六动作安装记录 · 2026-12-14

已在项目主板上更新应用分区并通过 USB 写入 128 GB TF 卡。69 个文件全部通过读回校验，播放器重新加载后返回 16、8、12、12、10、8 帧。原六张静态图已在卡上备份到 `/qiye/old-2b672aeb`。本次未目视确认屏幕效果。

本次采用用户上传的 [奶蛙图集](assets/pet/naifrog/spritesheet.webp)，与 [timerring 的仓库](https://github.com/timerring/codex-pet-naiwa) 中的 WebP 一致。原作者的许可和来源说明随包保留。

[打开动态预览](assets/pet/naifrog/动态预览.html) 可切换六种状态、暂停和逐帧查看。预览从导出的 TF 帧生成。待机 16 帧、任务 8 帧、专注 12 帧、聆听 12 帧、思考 10 帧、回答 8 帧，每帧 250 毫秒。回答用挥手和摊手示意，没有口型同步。

**USB 更新**。主板首次使用此功能需要烧录支持角色传输的应用。关机插卡再开机，接 USB 数据线，关闭占用串口的电脑助手或监视器。在 firmware 目录运行 `python upload_pet.py` 可查看卡容量和各动作帧数，`python upload_pet.py --write` 写入当前奶蛙包。脚本仅连接项目指定的主板。传输期间不要断电。每个文件由主板从卡上读回并校验 CRC32，全部通过后将旧资源改名为 `/qiye/old-xxxxxxxx`，再切换新目录并重新加载。中断传输可能留下 `/qiye/new-xxxxxxxx` 临时目录。保留终端显示的备份路径以便恢复。

**读卡器安装**。将 [奶蛙资源目录里的 qiye](assets/pet/naifrog/TF卡资源/qiye) 放到 FAT32 卡根目录，使用前先备份卡上已有的 `/qiye/pet`，保留其他目录。关机插卡再开机，查看「助手 → 设置」的 SD 状态。缺卡时仍用内置奶蛙静态图。

## 复现步骤

在仓库根目录安装 Pillow 后，运行 `python firmware/.debug-tools/import_pet_atlas.py firmware/assets/pet/naifrog/spritesheet.webp build/pet/TF --naifrog` 在独立目录重建。脚本把预览写在输出目录的上一级，请勿把候选输出指向正式资源。每帧 96 × 104，BGRA8888，39,936 字节。每个动作使用从 00 连续编号的 1 至 60 帧，间隔 250 ms。

| 动作 | 目录 | 帧数 | 每轮时长 |
| --- | --- | ---: | ---: |
| 待机 | idle | 16 | 4 秒 |
| 任务 | task | 8 | 2 秒 |
| 专注 | focus | 12 | 3 秒 |
| 聆听 | listening | 12 | 3 秒 |
| 思考 | thinking | 10 | 2.5 秒 |
| 回答 | speaking | 8 | 2 秒 |

[单帧基线](TF卡资源/README.md)供模拟器验证静态图和回退。板上使用[奶蛙动态资源](assets/pet/naifrog/TF卡资源/qiye/pet)，两套资源不能混写。
