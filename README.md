# Leaf

一扇窗口，一份 Markdown。打开已有文件直接阅读，按 **Ctrl+E** 编辑原文。新建窗口默认是空白编辑页。关闭最后一扇窗口即退出。

## 使用

Linux x86-64 提供单文件和便携目录两种形式，均无需安装编译器、mcpp 或其他开发工具。

| 选择 | 用法 |
| --- | --- |
| 单文件 `dist/leaf` | 复制这一个文件，保留可执行权限即可使用。首次启动会把约 82 MiB 运行库与程序展开到用户缓存 `$XDG_CACHE_HOME/mcpp/single-file/`，默认位于 `~/.cache`。缓存分区需要允许执行 |
| 便携包 `dist/leaf-0.1.0-x86_64-unknown-linux-gnu.tar.gz` | 解压后运行目录中的 `./leaf` 或 `bin/leaf`。整体搬移目录即可，不需要首次解包缓存。需要文件关联时推荐这一版 |

```sh
./leaf
./leaf README.md
./leaf /path/to/document.md
./leaf --read novel.md
./leaf --edit notes.md
./leaf -- -name.md
```

也可将单个本地文件拖到窗口。右下角的菜单和文档右键菜单包含全部常用操作。点左下角切换模式，点击字号恢复默认值。标题中的星号表示尚未保存。阅读视图不会写文件，主动保存未提交的编辑会先回到源码视图。

**关联文件**　在解压目录中执行 `./bin/register.sh` 添加“打开方式”，或执行 `./bin/register.sh --default` 将 Leaf 设为 Markdown 的默认应用。仅修改当前用户的桌面条目及所选关联，默认关联需要 xdg-mime。路径中允许空格。移动目录后重新执行。也可在文件管理器直接选择单文件版打开 .md。程序本身不会自动更改关联。

**运行环境**　实测 Debian 13.8、X11。包中带 Qt 6、XCB、Wayland 客户端、常用图像和输入法插件。需 Linux x86-64 图形桌面、系统动态加载器、glibc、libgcc_s、libstdc++ 以及字体。该构建的库引用最高达 GLIBC_2.39 和 GLIBCXX_3.4.30，旧系统建议在目标环境重编译。中文推荐 Noto Serif CJK SC、Noto Sans CJK SC 和 Noto Sans Mono CJK SC。中文组词需桌面输入法服务。未实机验证 Wayland、Windows 或其他发行版。

## 快捷键

| 操作 | 键位 |
| --- | --- |
| 新窗口、打开、保存、另存为、关闭 | Ctrl+N、Ctrl+O、Ctrl+S、Ctrl+Shift+S、Ctrl+W |
| 阅读与源码编辑互切 | Ctrl+E |
| 查找、下一个、上一个 | Ctrl+F、F3、Shift+F3 |
| 替换、跳转行 | Ctrl+H、Ctrl+G |
| 撤销、重做 | Ctrl+Z、Ctrl+Shift+Z |
| 复制、剪切、粘贴、全选 | Ctrl+C、Ctrl+X、Ctrl+V、Ctrl+A |
| 放大、缩小、重置 | Ctrl++ 或 Ctrl+=、Ctrl+-、Ctrl+0，也支持 Ctrl+滚轮 |
| 翻页、首尾 | PageUp / PageDown、Home / End，阅读时也可用空格和 Shift+空格 |
| 专注、全屏、退出临时操作 | F8、F11、Esc |

“显示”菜单提供跟随系统、浅色、深色、行号与状态栏。专注模式保留系统窗口边框并收起状态栏，全屏还隐藏标题栏。查找为忽略大小写的文本匹配。替换、跳转行会进入源码视图。Linux 配置在 `$XDG_CONFIG_HOME/Leaf/Leaf.conf`（默认 `~/.config/Leaf/Leaf.conf`），仅记窗口几何、主题、字号、行号和状态栏。

## 读写与边界

- 使用 [MD4C](https://github.com/mity/md4c) 的 CommonMark 解析器，启用表格、任务、删除线、脚注和自动链接。Qt 原生排版，引用、代码块、行内代码、列表、链接和本地图片离线可用。原始 HTML 按文本显示，不执行脚本，不访问远程图片。手动点击 HTTP、HTTPS 和 mailto 链接交给系统。数学公式保留源码，未加入排版引擎。
- 阅读时按可见区域排版，最多保留 128 个布局块和约 32 MiB 解码缓存。相对图片路径基于当前文件目录。图片超过 64 MiB 或 6400 万像素时显示替代文字。行内图片按单独一行排版。复杂表格、嵌套列表、脚注及标题锚点可能与浏览器不同。代码采用轻量关键词着色，不提供完整的语言语法分析。
- 编辑器保留纯文本、选区和撤销栈。视图切换依据 UTF-16 偏移定位。若渲染文字跨过不可见标记，优先保留位置并取消有歧义的选区。代码块和超长段落的可见行首可能略有偏差。超过 16,384 个 UTF-16 单元的源码行省略行内着色。极长单行编辑比普通分段文档慢，见[测试报告](TESTING.md)。
- 只接收合法 UTF-8，保留 BOM、空格、空行、末尾换行、YAML 和未识别语法。源码与原始字节分开保存。标准 LF、CRLF、CR 原样延续，混合行尾按未变的唯一行定位，重复行重排时按原顺序及主要风格推断。Qt 的保留字符 U+FDD0、U+FDD1 或无法无损装入编辑器的内容只允许阅读。
- 监视文件和父目录。外部修改、删除、移动或符号链接改指时可重新打开或另存为。写入前逐字节核验磁盘快照，暂存并同步后、原子替换前再核验一次。使用 [QSaveFile](https://doc.qt.io/qt-6/qsavefile.html)，禁止退回原地覆盖。写入失败时编辑内容仍在。非协作式外部写入者仍可能在最终检查和重命名之间竞争。
- 保存针对符号链接指向的实际文件，尝试保留普通权限位。原子替换可能拆开硬链接，无法保证保留属主、ACL 或扩展属性。异常退出保护已保存原件，不建立自动草稿或恢复数据库，未保存的改动可能丢失。没有针对突然断电做持久化保证。

## 从源码构建

本次验证使用 [mcpp](https://github.com/mcpp-community/mcpp) 2026.12.24.1、其自带工具链 LLVM 23.1.3、C++23 Modules 和 `import std`。系统提供 Qt Widgets 6.8.2、pkg-config、qmake6。Debian 上对应开发包为 qt6-base-dev、qmake6、pkg-config。完整打包还使用 libqt6gui6、qt6-wayland、qt6-translations-l10n、qt6-svg-plugins、fcitx5-frontend-qt6 等提供的本机插件。可选插件缺失时相应功能受限。当前 build.mcpp 针对 Linux ELF。

```sh
# 若 mcpp 安装在默认用户目录
export PATH="$HOME/.mcpp:$PATH"
mcpp --version
mcpp toolchain list
pkg-config --modversion Qt6Widgets
mcpp build
mcpp run
mcpp run -- --read README.md
mcpp test
mcpp pack
mcpp pack --pkg-format single-file
```

唯一顶层构建系统是 mcpp。初次解析需索引、工具链和包缓存，缓存就绪后可加 `--offline`。打包输出在 `target/dist/`。单文件打包器会另取它自己的 zstd 和 OS 模块。可用 `mcpp --agent-skill-doc`、`mcpp build --agent-skill-doc`、`mcpp pack --agent-skill-doc` 查看与本地版本一致的说明。

- 经 `mcpp search` 和 `mcpp info` 确认，索引中的模块包装 mcpplibs.mwrap.md4c 最高为 0.5.3.1。为使用原生脚注回调，采用 compat.md4c 0.6.0，启用 html 特性以复用实体表。链接脚本隔离 md_parse，避免与系统 Qt 的旧版 MD4C 互相覆盖。
- 索引中的 xim:qt-base 6.11.1 为工具与运行环境包。本机已有 Qt 6.8.2 SDK、输入法及桌面插件，直接通过 pkg-config 链接。mcpp 的 LLVM 使用 libc++，Qt 使用 libstdc++，模块间使用 Qt 类型，避免通过 Qt 边界传递 C++ 标准库类型或 RTTI。
- 沿用初始工程的 mcpplibs.mtest 0.11.3，只用于测试。本版 mcpp 生成的 v2 lock 文件不含开发依赖，按清单约束重新解析。项目清单和锁文件都已纳入 Git。

核心源码在 [src](src/)，分别负责文件快照、Markdown 解析、阅读布局、原生编辑和窗口交互。项目使用 [Apache-2.0](LICENSE)，MD4C 采用 [MIT 许可](resources/MD4C-LICENSE.md)。打包工具未自动识别 MD4C 上游的嵌套许可文件，build.mcpp 已将它随包放在 bin 目录。第三方运行库各自沿用原许可。
