# DrawReplay 便携版

Windows x64。完整解压后运行 DrawReplay.exe，保留同目录的 DLL 和 FFmpeg。启动时仅预览示例，点击「开始分析」后按空格播放。支持把图片或 .drp 拖到窗口内，也能将文件作为启动参数。

## 操作

1. 导入 PNG、JPG、BMP、WebP 或 GIF 首帧。透明区域以白纸合成。点击「开始分析」在本机分析，等待色块数和线条数出现。
2. 左侧切换原图、草稿、墨线、色块、方向、灰度等视图。滚轮缩放，拖动画布，双击复位。点击底部时间轴回到回放。调整线稿灵敏度、精细度后点「重新分析」。
3. 设置时长、帧率、尺寸、光标。阶段时长按相对权重分配，播放速度只改变预览。可添加本地配乐，导出时循环并淡出。配乐不随工程保存。
4. 导出视频时选 MP4 或 WebM。奇数宽高向右或向下补一像素白边。原图输出时以 8 位 RGB 画布为准，视频压缩会带来色差。原图最大 4000 万像素、单边 16384。分析最长边 1560，原尺寸视频上限约 1258 万像素，超出请选 4K 或更小的长边。
5. 保存工程生成 .drp，内含图片和参数，导入后点击「开始分析」重新计算，无需联网。先应用分析参数再保存。

## 工作方式

根据局部灰度、边缘、细化骨架、切线和笔宽重建路径。按 Lab 差异合并相邻区域，用结构张量引导受区域边界约束的笔刷。各像素有独立阶段时间，最后逐步写回原图。模拟的笔顺不代表原作者的真实画法。高纹理和低对比图会出现碎线或缺线，纯色图可能缺少线稿。

## 构建和验证

源码目录运行 build.ps1。依赖布局见脚本，使用 MSVC 2022、CMake、Qt 6.8.3、OpenCV 4.11 和 imageio-ffmpeg 提供的 Windows FFmpeg。便携包无需 Python。设置 QT_QPA_PLATFORM=offscreen 运行 DrawReplay.exe --check examples/Summer-Breeze.png --video qa/test.mp4 可检查首帧、完成阶段之前的像素一致性及编码。使用 --ui-test 检查导入和手动分析。

Qt 动态库来自 https://download.qt.io/archive/qt/6.8/6.8.3/ ，OpenCV 来自 https://github.com/opencv/opencv/releases/tag/4.11.0 ，FFmpeg 独立进程来自 https://www.gyan.dev/ffmpeg/builds/ 。保留各组件原始许可。
