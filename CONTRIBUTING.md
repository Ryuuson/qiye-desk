# 第五组协作

第一次在 GitHub 仓库点 Code，复制 HTTPS 地址，用 GitHub Desktop 的 Clone repository 或 git clone 下载。已有项目的整合人直接使用原工作区。每次开始前查看 Issues，在对应任务下留言认领，避免两人重复实现。

1. 切到 main，点 Fetch origin，若有更新再点 Pull origin。
2. 从 main 创建新分支，例如 `feature/motion-eval` 或 `feature/pet-behavior`。同一任务继续用原分支。
3. 只勾选本任务改过的文件，提交后点 Publish branch 或 Push origin。先提交小步进度，不必等到全部完成。
4. 点 Create Pull Request，目标选择 main，描述里写 `Closes #任务编号`，附运行步骤、实际结果和遗留问题。还没做完可开 Draft PR。
5. 整合人检查后合并。其余人在本地切回 main 再拉取。Git 不会自动上传未提交的文件。

主板只有一块，模拟和数据回放可以并行。公用界面、主板烧录、固件发布由整合人协调。先从已有数据开始，新增采样另命名，勿覆盖 motion.csv。仓库不存 Wi-Fi 私人凭据、账号令牌、原始语音、聊天记录、构建缓存和整片镜像。

## 从 Git 克隆后的环境差异

组内开发说明最初随 ZIP 发布。Git 仓库带项目源码和依赖库，不带 Windows 可执行文件、ESP32 工具链或 build 产物。仅看演示和做 Python 回放无需编译。需要构建时先安装 [Arduino CLI](https://arduino.github.io/arduino-cli/) 并加入 PATH，再按组内说明运行 setup-team.ps1 和 build.ps1。首次安装需联网。不要向 Git 提交生成的固件。
