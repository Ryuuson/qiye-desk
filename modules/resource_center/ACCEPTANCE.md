# A · 自测与整合人验收

以下命令由组员实现模块后运行。先在根目录安装公共检查依赖和本模块依赖，运行时不需要联网。

```powershell
python -m pip install -r modules/contracts/requirements.txt -r modules/resource_center/requirements.txt
python -m modules.resource_center.app
```

1. **#1** 用一张竖图和一张横图操作。调整裁剪、顺序和强调色，指定第二张为壁纸。核对首页时钟卡跟随换图且不拉伸，相册仍显示完整横图，原图不变。导出文件到 `modules/resource_center/out/qiye-resources.zip`。
2. 在另一个终端执行下面的命令，第一轮需看到 `PASS resource`。图片解码为 RGB，且没有烘焙的桌面文字。
3. **#2** 加一条签文和一条餐饮选项，附带角色后导出再导入，确认颜色、顺序、列表和角色帧数不变。换一个缺图的包，导入应失败，原工作内容仍可用。
4. 第二轮提交自动测试并运行下方第二条命令。整合人另换图片，独立完成导出、回读、USB 预览和实机翻页，记录实际采用的提交号。

```powershell
python modules/contracts/check.py resource modules/resource_center/out/qiye-resources.zip
python -m unittest discover -s modules/resource_center/tests
```

PR 附启动命令、界面截图、实际输出、一个失败分支以及对应处理方式。无板时标注电脑预览。
