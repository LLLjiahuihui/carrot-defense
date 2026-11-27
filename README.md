# 保卫萝卜 · Carrot Defense

塔防小游戏「保卫萝卜」的两种实现：**网页版**（单文件 HTML）与 **C 语言版**（raylib）。C 版由网页版忠实移植而来，玩法、数值、关卡、波次、炮塔 / 怪物 / 装扮种类与原版完全一致，仅渲染层与音效实现不同。

## 游戏内容

- 15 关 × 每关 20 波；13 种怪物、7 种炮塔、8 套装扮
- 障碍（巨石 / 大树 / 荆棘 / 水晶）可击碎，解锁建造槽位
- 第 10 波起怪物会拆塔；炮塔有血量且不会自动回血
- 每种怪物死亡、每种炮塔开火都有各自的程序化音效
- 星级与装扮自动保存：网页版存浏览器 `localStorage`，C 版存运行目录的 `carrot_save.txt`

## 仓库结构

```text
.
├── index.html              # 网页版：浏览器直接打开，同时作为 GitHub Pages 首页
├── src/
│   └── carrot-defense.c    # C 语言版：单文件源码（约 2300 行）
├── README.md               # 本说明
└── .gitignore
```

---

## 一、网页版

`index.html` 是零依赖单文件（原生 HTML + CSS + JavaScript + Canvas 2D），无需安装、无需联网。

- 直接用浏览器打开 `index.html` 即可游玩。
- 若要通过 GitHub Pages 分享：仓库 **Settings → Pages → Build and deployment**，Source 选择 `Deploy from a branch`，分支选 `main`、目录选 `/ (root)`，保存后访问 `https://<用户名>.github.io/<仓库名>/`。

---

## 二、C 语言版

### 1. 安装 raylib

本项目使用 **raylib 5.x**（4.x 也可，代码已做兼容处理）。

**Windows（推荐 MSYS2 + MinGW-w64）**

1. 安装 MSYS2：<https://www.msys2.org/>
2. 在 MSYS2 UCRT64 终端中执行：
   ```bash
   pacman -Syu
   pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-raylib
   ```
3. 运行前把 raylib 的 DLL 复制到可执行文件所在目录，通常位于 `C:\msys64\ucrt64\bin\libraylib.dll`。

**Windows（Visual Studio + vcpkg）**

```bash
vcpkg install raylib:x64-windows
```

然后在 VS 中新建 C 控制台项目并包含 `carrot-defense.c`；在「项目属性 → C/C++ → 附加包含目录」添加 raylib 头文件路径，「链接器 → 附加库目录」添加 raylib 库路径，「附加依赖项」填入 `raylib.lib`。

**Linux（Debian / Ubuntu）**

```bash
sudo apt install libraylib-dev build-essential
```

**macOS（Homebrew）**

```bash
brew install raylib
```

### 2. 编译

在 `src/` 目录下执行（UCRT64 / Linux / macOS 均适用，链接参数基本一致）：

```bash
cd src
gcc carrot-defense.c -o carrot-defense -lraylib -lm -lpthread -ldl -lrt
```

MSYS2 MinGW-w64 若需链接 OpenGL，可改为：

```bash
gcc carrot-defense.c -o carrot-defense -lraylib -lopengl32 -lgdi32 -lwinmm -lm -lpthread
```

macOS 可能需要额外框架：

```bash
gcc carrot-defense.c -o carrot-defense -lraylib -framework OpenGL -lm
```

> 若报 `cannot find -lraylib`，请确认 raylib 开发库已安装且库路径正确。

### 3. 运行

```bash
./carrot-defense
```

Windows 下双击 `carrot-defense.exe`，或与 `libraylib.dll` 放在同一目录后运行。

窗口大小为 1080×768：上方 48px 是状态栏，下方 720×720 是游戏区。

---

## 三、操作说明

| 操作 | 说明 |
|------|------|
| 鼠标左键点空槽位 | 打开建造菜单，按金币从低到高排列 7 种炮塔 |
| 鼠标左键点已建炮塔 | 打开面板：升级 / 更换 / 出售 |
| 点被障碍占据的槽位 | 查看障碍血量，需先让炮塔打碎它 |
| 顶部「快进」 | 1x / 2x 切换 |
| 顶部「暂停」「音效」 | 暂停游戏 / 开关声音 |
| 顶部「选关」「换装扮」 | 关卡选择与萝卜衣橱 |

每关 20 波，打完结算，关与关之间由玩家决定是否继续；炮塔不会自动回血，被拆掉需重建；星级与装扮会自动保存。

---

## 四、关于中文字体（C 版）

程序启动时依次尝试加载以下系统字体用于渲染中文：

```text
C:/Windows/Fonts/msyh.ttc   (微软雅黑)
C:/Windows/Fonts/simhei.ttf (黑体)
C:/Windows/Fonts/msyhbd.ttc
C:/Windows/Fonts/Deng.ttf   (等线)
```

若都找不到，会回退到 raylib 默认字体（不含中文字形，界面中文会显示为方块，但游戏仍可运行）。Linux / macOS 用户如需中文，请把一个中文字体文件（如 `NotoSansCJK.ttf`）放到程序目录，并在源码 `loadFont()` 函数的 `paths[]` 数组中加入该文件名。

---

## 五、C 版与网页版的差异

- 渲染由 HTML Canvas 2D 改为 raylib；渐变、贝塞尔、发光等用等价的图形指令近似还原。
- 音效由浏览器 Web Audio 改为运行时程序化合成 PCM（每种怪物 / 炮塔仍各不相同）。
- 原版用到 emoji 图标（🥕💰 等），C 版界面改用中文文字（raylib 字体不支持彩色 emoji）。
- 状态栏、选关、衣橱、结算面板由 HTML/CSS 改为 raylib 直接绘制，交互与布局保持一致。

---

## 六、整理说明

本仓库由三个原始文件整理而来：

| 原始文件 | 整理后 |
|----------|--------|
| `carrot-defense(2).html` | `index.html` |
| `carrot-defense(1).c` | `src/carrot-defense.c` |
| `README(1).md` | 合并进本 `README.md` |

文件名已规范化（去掉微信下载产生的序号后缀），代码内容未作功能性改动。

## 许可证

暂未指定开源许可证。如需公开发布，请自行在仓库设置中添加 LICENSE 文件。
