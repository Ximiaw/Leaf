# Leaf

Leaf 是一款面向 Linux 桌面的轻量 Markdown 阅读器和源码编辑器。每个窗口打开一份文件，默认进入阅读模式。按 **Ctrl+E** 切换到源码，按 **Ctrl+S** 保存。

[下载最新版](https://github.com/Ximiaw/Leaf/releases/latest) · [图片与链接](#图片与链接) · [快捷键](#快捷键) · [从源码构建](#从源码构建) · [测试与性能](TESTING.md)

## 下载与运行

[Leaf v0.3.2](https://github.com/Ximiaw/Leaf/releases/tag/v0.3.2) 提供两种 **Linux x86-64** 发行包，都可离线阅读，无需安装 Qt、编译器或 mcpp。当前没有 Windows 版。

| 下载 | 如何选择 |
| --- | --- |
| [单文件版](https://github.com/Ximiaw/Leaf/releases/download/v0.3.2/leaf-0.3.2-x86_64-linux-gnu) · 约 34 MiB | 只需复制一个文件。首次运行会解压约 106 MiB 到用户缓存，缓存所在分区需允许执行程序。 |
| [便携压缩包](https://github.com/Ximiaw/Leaf/releases/download/v0.3.2/leaf-0.3.2-x86_64-unknown-linux-gnu.tar.gz) · 约 40 MiB | 适合长期使用，可注册桌面图标和文件关联。解压即用，迁移时复制整个目录。 |

需要校验下载文件时，将 [SHA256SUMS](https://github.com/Ximiaw/Leaf/releases/download/v0.3.2/SHA256SUMS) 放在同一目录，执行 `sha256sum --check --ignore-missing SHA256SUMS`。

### 单文件版

在下载目录中赋予执行权限，然后启动 Leaf。

```sh
chmod +x leaf-0.3.2-x86_64-linux-gnu
./leaf-0.3.2-x86_64-linux-gnu
```

### 便携版与默认打开方式

把压缩包放到希望长期存放 Leaf 的位置，再解压运行。

```sh
tar -xzf leaf-0.3.2-x86_64-unknown-linux-gnu.tar.gz
cd leaf-0.3.2-x86_64-unknown-linux-gnu
./leaf
```

要让文件管理器用 Leaf 打开 Markdown，在解压后的目录中选择以下一种操作。

- 执行 `./bin/register.sh`，将 Leaf 添加到“打开方式”列表。
- 执行 `./bin/register.sh --default`，同时将 Leaf 设为当前用户的 Markdown 默认应用。此操作需要 `xdg-mime`。

脚本会记录程序的绝对路径。移动便携目录后，请在新位置重新执行所选命令。

**系统要求**　需要 Linux x86-64 图形桌面、系统字体和兼容的运行库。发行包包含 Qt 6、XCB、Wayland 客户端及常用输入法和图片插件，所需的最高符号版本为 `GLIBC_2.39` 和 `GLIBCXX_3.4.30`。旧系统可尝试[从源码构建](#从源码构建)。中文推荐 Noto Serif CJK SC 和 Noto Sans CJK SC。已在 Debian 13 和 X11 环境验证，Wayland 尚未实机验证。

## 使用

直接启动会打开空白编辑页。可以按 **Ctrl+O** 选择文件，也可以把一个 Markdown 文件拖进窗口。关闭最后一个窗口时，Leaf 随即退出。

以下命令在便携版解压目录中运行。单文件版使用相同参数，将 `./leaf` 换成下载的可执行文件名即可。

```sh
./leaf README.md                  # 默认阅读
./leaf --read README.md           # 指定阅读模式
./leaf --edit README.md           # 直接编辑源码
./leaf --anchor 快捷键 README.md  # 跳到指定标题
./leaf --image o.png              # 在独立窗口中查看图片
```

如果文件名以短横线开头，在文件名前加 `--`，例如 `./leaf -- -name.md`。

### 显示与主题

右键点击文档或点击窗口右下角的 **⋯**，在 **显示** 中选择 **跟随系统**、**浅色** 或 **深色**。主题会立即应用到所有已打开的文档窗口，无需重启。

跟随系统时，Leaf 优先读取 Linux 桌面门户的颜色偏好。门户不可用或未指定偏好时，使用 Qt 的主题提示和调色板。手动选择浅色或深色后，桌面主题变化不会覆盖该选择。

**显示** 菜单还可切换行号、状态栏、专注模式和全屏。点击左下角切换阅读与编辑，点击字号恢复默认大小。窗口位置、主题和字号等偏好保存在系统用户配置目录中。

## 快捷键

| 操作 | 键位 |
| --- | --- |
| 新建窗口、打开、保存、另存为、关闭 | Ctrl+N、Ctrl+O、Ctrl+S、Ctrl+Shift+S、Ctrl+W |
| 切换阅读与编辑 | Ctrl+E |
| 查找、下一处、上一处 | Ctrl+F、F3、Shift+F3 |
| 替换、跳转到行 | Ctrl+H、Ctrl+G |
| 撤销、重做 | Ctrl+Z、Ctrl+Shift+Z |
| 复制、剪切、粘贴、全选 | Ctrl+C、Ctrl+X、Ctrl+V、Ctrl+A |
| 放大、缩小、重置字号 | Ctrl++ 或 Ctrl+=、Ctrl+-、Ctrl+0，也支持 Ctrl+滚轮 |
| 阅读时向下翻页、向上翻页 | 空格、Shift+空格，也可使用 PageDown、PageUp |
| 阅读时跳至开头、末尾 | Home、End |
| 专注模式、全屏、退出当前操作 | F8、F11、Esc |

查找忽略大小写。替换和跳转到行会切换到源码编辑模式。

## 阅读与编辑

- **Markdown 支持**　使用 [MD4C](https://github.com/mity/md4c) 解析 CommonMark、表格、任务列表、删除线、脚注和自动链接。支持代码高亮。原始 HTML 以文本显示，文档中的脚本不会执行。
- **长文档**　按可见区域排版。切换模式时尽量保留位置、选区和撤销历史。超长段落可能影响折行和输入速度。具体测量见[测试报告](TESTING.md)。
- **显示限制**　数学公式保留源码。图片单独成行，超过 64 MiB 或 6400 万像素的图片显示替代文字。复杂表格、嵌套列表、脚注和标题锚点的显示可能与浏览器不同。

## 图片与链接

正文和表格都可以放图片。相对路径以当前文档所在目录为起点。

| Markdown 写法 | 阅读时的行为 |
| --- | --- |
| `[原始设定图](o.png)` | 显示文字链接，点击查看原图 |
| `[原始设定图]\(o.png)` | 反斜杠转义了左括号，显示为普通文字，无法点击 |
| `![说明](<图片/示例 图.png>)` | 显示图片，点击查看原图。尖括号用于包含空格的路径 |
| `[![缩略图](small.png)](large.png)` | 显示缩略图，点击打开外层链接指向的大图 |
| `[安装说明](指南.md#安装)` | 在新的 Leaf 进程中打开另一份文档并定位到标题 |
| `[回到开头](#leaf)` | 在当前文档内跳到对应标题。脚注也在当前窗口定位 |

**本地图片**　Leaf 优先通过 `xdg-open` 调用系统默认图片查看器。如果启动失败或系统报告打开失败，Leaf 会在独立进程中尝试用 Qt 查看图片。支持的格式取决于系统关联和图片插件。

Leaf 看图窗口只显示图片。用滚轮或 **+ / -** 缩放，拖动平移，双击在原始尺寸与适应窗口之间切换，按 **0** 恢复适应窗口，按 **Esc** 或 **Ctrl+W** 关闭。

**网络图片**　默认不联网。对于信任的文档，点击任一网络图片占位图，即可允许 Leaf 在图片进入可见区域时加载。加载失败可点击重试。切换文件、重新打开或修改源码后再次进入阅读模式，需要重新允许。点击已加载的图片会打开外层链接。若没有外层链接，Leaf 会在独立窗口查看缓存预览，分辨率可能低于原图，不会再次下载。

**网页与邮件**　Leaf 启动独立的 `xdg-open` 进程，把链接交给系统默认应用。浏览器或邮件客户端可能复用已有窗口。

## 文件与保存

Leaf 直接编辑 UTF-8 原文，保留 BOM、空格、空行、YAML Front Matter 和未知 Markdown 语法。仅阅读或对未修改的原文件按保存，都不会重写文件。标题栏的星号表示有未保存的修改。

- **只读保护**　如果文档含有 Qt 保留字符 U+FDD0、U+FDD1，或编辑器无法无损载入原文，Leaf 会保留阅读模式。
- **换行**　保留 LF、CRLF 或 CR。对于混合换行，优先按未改动的行匹配原始行尾。重复行重排后，部分行尾需要根据原顺序和主要换行风格推断。
- **外部修改**　文件被修改、移动或删除时，Leaf 会提示。若要保留当前编辑，请先另存为其他文件。保存失败时，编辑内容仍留在窗口中。
- **原子保存**　保存前核对磁盘内容，先将数据写入临时文件，再用 [QSaveFile](https://doc.qt.io/qt-6/qsavefile.html) 替换目标。对于符号链接，写入实际目标并保留链接。
- **限制**　原子替换可能拆开硬链接，无法保证保留属主、ACL 或扩展属性。其他程序仍可能在最后一次检查与替换之间写入。Leaf 不创建自动恢复草稿，异常退出可能丢失尚未保存的编辑。

## 从源码构建

项目使用 C++23 Modules 和 `import std`，由 [mcpp](https://github.com/mcpp-community/mcpp) 构建。已验证的环境为 mcpp 2026.12.24.1、LLVM 23.1.3 和 Qt Widgets 6.8.2。当前[构建脚本](build.mcpp) 面向 Linux ELF。

在 Debian 上准备 `qt6-base-dev`（含 Qt Widgets、Qt Network 和 Qt D-Bus）、`qmake6`、`pkg-config` 和 `binutils`，确保 `mcpp` 已在 `PATH` 中。主题测试使用 `dbus-daemon` 创建隔离会话。HTTPS 图片需要 Qt 的 OpenSSL 插件、OpenSSL 运行库和系统 CA 证书，外部链接需要 `xdg-utils`。从仓库根目录运行以下命令。

```sh
mcpp build
mcpp test
mcpp run -- --read README.md
```

制作便携包或单文件版时，选择对应的打包命令。命令结束时会打印生成文件的位置。

```sh
mcpp pack                           # 便携压缩包
mcpp pack --pkg-format single-file  # 单文件版
```

首次构建需获取工具链、包索引和依赖，缓存齐全后可加 `--offline`。打包时会从本机 Qt 安装中收集插件和翻译。若要支持 Wayland、SVG、中文界面翻译或 Fcitx 5，请安装对应的 `qt6-wayland`、`qt6-svg-plugins`、`qt6-translations-l10n` 和 `fcitx5-frontend-qt6`。

依赖见[项目清单](mcpp.toml)和[锁文件](mcpp.lock)。Markdown 解析使用 `compat.md4c` 0.6.0，测试使用 `mcpplibs.mtest` 0.11.3。核心代码在 [src](src/)，测试用例在 [tests](tests/)。

## 许可

Leaf 采用 [MIT 许可证](LICENSE)。Markdown 解析器的许可见 [MD4C 许可证](resources/MD4C-LICENSE.md)。发行包所含依赖的版权声明和许可条款可在[第三方许可包](https://github.com/Ximiaw/Leaf/releases/download/v0.3.2/leaf-0.3.2-licenses.tar.gz)中查看。
