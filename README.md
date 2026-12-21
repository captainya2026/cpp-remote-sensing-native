# 遥感空间决策平台 · Qt 桌面版

本分支使用 Qt Widgets、C++17、OpenCV 和 GDI+。四个一级分区及 15 个子页沿用原业务分组。网页基线见 web-baseline 标签。桌面版和原工程的数据目录相互独立。

## 本机使用

双击 build/Release/RemoteSensing.exe。请保留工程目录和一同生成的 DLL。程序在当前进程内启动仅限本机的 C++ 接口，端口动态分配，退出时关闭。无需浏览器、Python、Node 或 Streamlit。

- 数据管理提供影像、下载、资料、样本四页。先在影像库导入数据，参考资料单独保存到 survey.sqlite3。
- 多维工作台可切换综合叠加与三个单层。道路阻断模拟中用鼠标选择起终点或阻断位置。距离按像素计算。
- 农业自有数据需要至少三期以 YYYY-MM-DD 开头、覆盖相同地块的 GeoTIFF，含 plot 属性的 WGS84 GeoJSON 和 plot,crop,yield_kg_ha 调查表。分类或联合预测留空待测行的作物与单产。独立估产填写作物并留空单产。点击表中地块查看曲线。在对应标签页分别导出或归档。
- 任务管理查询、改号与删除记录。图层展示查看和导出栅格。农业表格记录通过任务详情查看。植被分析为即时计算，手动导出 PNG 和分区统计。
- 数据来源见 native/assets/sources.md。小麦模板是田间传感器实验，不能代表任意卫星数据的精度。

## 重新构建

使用 Windows x64、MSVC、CMake、Qt 6.8.3 MSVC 版及 OpenCV world。本机使用以下命令。新电脑先配置对应 SDK，调整路径。Git 不含 build、runtime、models、datasets 和数据库。准备资源时脚本从已有完整工程的本地环境复制原生文件和样例，不执行 Python。没有这些资源时克隆源码无法直接运行全部模型。

```powershell
./scripts/native-runtime.ps1 -Source "$HOME/Desktop/cpp_project"
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH="$PWD/build/qt" -DOpenCV_DIR=C:/opencv/build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

关闭桌面版后运行集成测试。测试在临时数据库操作，日志在 build/smoke.txt。

```powershell
$env:QT_QPA_PLATFORM="offscreen"
Start-Process ./build/Release/RemoteSensing.exe -ArgumentList '--smoke' -Wait -PassThru -WindowStyle Hidden
Remove-Item Env:QT_QPA_PLATFORM
```

## 边界

本版保留 C++ 算法和主要业务入口。原网页的 Winnipeg 七分类、大麦跨年验证、专题复核及完整报表交互尚未全部移植。下载需要网络。界面上的农业数据整理及道路重算是同步操作，大数据可能短暂阻塞。尚未验证全新电脑部署。