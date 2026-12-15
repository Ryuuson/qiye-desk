# 第五组 · 用 GitHub Desktop 交付

两份已验收的模块源码都已入库。**12 月 18 日前把后续改动推到自己的分支。** 不用重新交源码 ZIP，也不用开 PR。资源中心导出的产品资源包仍然使用 ZIP。

| 负责人 | Current Branch 选择 | 只提交这个目录 | 提交前试一次 |
|---|---|---|---|
| [A · 资源管理中心](modules/resource_center/TASKS.md) | `feature/resource-center` | `modules/resource_center/` | 换封面、改色、立即导出，再导入 |
| [B · 环境感知引擎](modules/context_engine/TASKS.md) | `feature/context-engine` | `modules/context_engine/` | 回放空闲和恢复，核对进程结束事件 |

## 第一次切换

1. 接受 GitHub 协作邀请，在 GitHub Desktop 登录同一账号。打开 [qiye-desk](https://github.com/Ryuuson/qiye-desk)，点 **Fetch origin**。
2. 在 **Current Branch** 搜索上表中的分支并切换。分支已由整合人创建。若此前用 ZIP 开发或本地有未提交改动，保留原目录，先在空目录克隆仓库，切到自己分支后只带入上次交件以来的新改动。
3. 按任务单的启动方法试一次。不要把整个旧工程覆盖到新仓库。

## 每次更新

1. 开工前确认分支，点 **Fetch origin**，如有更新点 **Pull origin**。
2. 修改自己的模块，试通改动涉及的流程。在 **Changes** 核对文件，只勾选本模块源码、必要依赖和说明。不要提交虚拟环境、out、个人图片、真实采集记录或密钥。
3. 写一句改动摘要，点 **Commit to 当前分支**，再点 **Push origin**。之后一直沿用这条分支。
4. 告诉整合人改了什么、怎么试、有无遗留问题。例如「A 已推送，改色后立即导出可看到新颜色，启动方式不变。」

公共接口变动先和整合人协调。main 由整合人合并，整合人负责 USB、写卡及实机验收。遇到冲突保留本地工作，联系整合人，不要强制推送。
