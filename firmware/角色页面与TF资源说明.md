# 角色页面与 TF 资源

## 奶蛙动态资源 · 2026-12-14

已在项目主板上更新应用分区并通过 USB 写入 128 GB TF 卡。69 个文件全部通过读回校验，播放器重新加载后返回 16、8、12、12、10、8 帧。原六张静态图已在卡上备份到 `/qiye/old-2b672aeb`。本次未目视确认屏幕效果。

本次采用用户上传的 [奶蛙图集](assets/pet/naifrog/spritesheet.webp)，与 [timerring 的仓库](https://github.com/timerring/codex-pet-naiwa) 中的 WebP 一致。原作者的许可和来源说明随包保留。

[打开动态预览](assets/pet/naifrog/动态预览.html) 可切换六种状态、暂停和逐帧查看。预览从导出的 TF 帧生成。待机 16 帧、任务 8 帧、专注 12 帧、聆听 12 帧、思考 10 帧、回答 8 帧，每帧 250 毫秒。回答用挥手和摊手示意，没有口型同步。

**USB 更新**。主板首次使用此功能需要烧录支持角色传输的应用。关机插卡再开机，接 USB 数据线，关闭占用串口的电脑助手或监视器。在 firmware 目录运行 `python upload_pet.py` 可查看卡容量和六种状态的帧数，`python upload_pet.py --write` 写入当前奶蛙包。脚本仅连接项目指定的主板。传输期间不要断电。每个文件由主板从卡上读回并校验 CRC32，全部通过后将旧资源改名为 `/qiye/old-xxxxxxxx`，再切换新目录并重新加载。中断传输可能留下 `/qiye/new-xxxxxxxx` 临时目录。保留终端显示的备份路径以便恢复。

**读卡器安装**。将 [奶蛙资源目录里的 qiye](assets/pet/naifrog/TF卡资源/qiye) 放到 FAT32 卡根目录，使用前先备份卡上已有的 `/qiye/pet`，保留其他目录。关机插卡再开机，查看「助手 → 设置」的 SD 状态。缺卡时仍用内置角色。

## 组员如何复现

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
