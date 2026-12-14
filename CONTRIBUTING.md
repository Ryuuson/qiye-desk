# 第五组协作

第一次在 GitHub 仓库点 Code，复制 HTTPS 地址，用 GitHub Desktop 的 Clone repository 或 git clone 下载。已有项目的整合人直接使用原工作区。每次开始前查看 Issues，在对应任务下留言认领，避免两人重复实现。

1. 切到 main，点 Fetch origin，若有更新再点 Pull origin。
2. 每个 Issue 一个分支和一个 PR，例如 `team/a1-scenes`、`team/b1-trace`。A 只改 `team/pet/`，B 只改 `team/motion/`。目录由组员新建。第二项需要第一项文件时，先等第一项合并，或从原分支继续并注明依赖。
3. 只勾选本任务改过的文件，提交后点 Publish branch 或 Push origin。先提交小步进度，不必等到全部完成。
4. 点 Create Pull Request，目标选择 main，描述里用 `Refs #1` 关联自己的实际任务号。先交草稿可开 Draft PR。按模板补齐自测，回到任务留言「已交自测」并附 PR 链接。
5. 整合人对照[总表](https://github.com/Ryuuson/qiye-desk/issues/5)独立复核、决定合并与关闭。组员收到修改意见后继续推送原分支，不自行合并、关闭或烧录。其余人在本地切回 main 再拉取。

## AI 辅助与证据

允许使用 DeepSeek 等工具。提交人用两三句话说明工具做了什么、自己验证了什么、还有什么不确定。无需提交私人对话。给外部服务的内容只限必要且脱敏的片段。禁止发送私有仓库、账号和设备凭据、原始录音或个人数据。

图表要能从原始数据算出，预览要能从原图重建。说明引用的文件、函数、数据行或素材许可。模拟、实测与设想分别标记。没有设备或工具运行失败时，保留报错和卡点，不填推测数值。复核按可重复结果和本人能否解释改动进行。

主板只有一块，模拟和数据回放可以并行。公用界面、主板烧录、固件发布由整合人协调。先从已有数据开始，新增采样另命名，勿覆盖 motion.csv。仓库不存 Wi-Fi 私人凭据、账号令牌、原始语音、聊天记录、构建缓存和整片镜像。

## 从 Git 克隆后的环境差异

组内开发说明最初随 ZIP 发布。Git 仓库带项目源码和依赖库，不带 Windows 可执行文件、ESP32 工具链或 build 产物。仅看演示和做 Python 回放无需编译。需要构建时先安装 [Arduino CLI](https://arduino.github.io/arduino-cli/) 并加入 PATH，再按组内说明运行 setup-team.ps1 和 build.ps1。首次安装需联网。不要向 Git 提交生成的固件。
