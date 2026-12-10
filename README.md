# 義肢奧運會 (Prosthetic Olympics)

2D 物理派對遊戲。本分支 (`cpp-remake`) 是以 C++20 重製的作品集專案。

- 網頁玩法驗證原型：見 [prototype/README.md](prototype/README.md)
- 設計文件：[docs/superpowers/specs/2026-12-11-cpp-remake-design.md](docs/superpowers/specs/2026-12-11-cpp-remake-design.md)
- 實作計畫：[docs/superpowers/plans/](docs/superpowers/plans/)

## 建置 (Windows / MSVC)

```
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
ctest --preset windows-msvc-debug
```
