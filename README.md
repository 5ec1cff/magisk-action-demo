# Magisk Action 输入演示

独立的 Magisk 模块示例，用于演示 Action 终端的键盘、中文输入、粘贴和触摸操作。
当前构建目标为 Android 8（API 26）及以上的 x86_64，适用于 x86_64 模拟器。

## 接口检测

程序在修改终端状态或输出全屏控制序列之前，读取管理器提供的环境变量：

```sh
MAGISK_ACTION_VERSION=1
MAGISK_ACTION_CAPABILITIES='keyboard mouse paste resize'
```

- 接口版本必须是大于等于 1 的整数，它与 Magisk 本体或 App 的版本号无关。
- 能力列表必须包含 `keyboard`、`mouse`、`paste`、`resize` 四个完整词，未知能力名会被忽略。
- 未声明版本、版本过旧、版本值无效或缺少能力时，程序打印普通文本提示并以状态码 1 退出。
- 检测通过后，还会确认 stdin、stdout 是终端，再进入交互界面。

官方 Magisk 31.1 即使为 stdin、stdout 分配了 PTY，也没有这套接口标识。
在这样的旧版界面中，demo 会提示更新并退出，不会停在无法操作的界面。
直接从 CLI 启动、但没有这些环境变量时，也会提示并退出。
这些变量用于描述管理器提供的能力，不能验证管理器是否正确实现了声明的功能。

## 构建与安装

需要 Linux、Python 3 和 Android NDK。默认使用 `ANDROID_NDK_HOME`，未设置时使用
`~/Android/Sdk/ndk/magisk`，也可以手动指定：

```sh
python3 build.py --ndk /path/to/android-ndk
```

生成的模块为 `out/action-input-demo.zip`，可从 Magisk 模块页面安装。
构建产物不纳入 Git。仓库和构建过程不依赖本地 Magisk 源码目录。

安装后重启，在模块页面点击 **Action**：

- 右上角键盘按钮：手动打开或关闭软键盘。
- 方向键选择按钮，Enter 确认，也可以触摸按钮。
- 输入中文、emoji 或粘贴文字，Enter 提交。
- 触摸拖动显示坐标，鼠标滚轮调整计数。
- Ctrl+R 重置，Ctrl+C 退出。
- Mouse 关闭后拖动变为滚动输出，可用方向键选中 Mouse 并按 Enter 重新开启。

## 测试

需要本机 C 编译器和 Python 3。测试会编译本机版本，并使用真实 PTY 验证旧版提示、
能力词匹配、交互启动和终端状态恢复：

```sh
python3 -B tests/test_demo.py
```
