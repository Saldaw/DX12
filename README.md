# DX12 Box — проект по трём частям курса

Сборка (Windows, Visual Studio 2019/2022, Windows SDK 10):

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\Release\DX12Box.exe [модель.obj]
```

Если CMake находит `fxc.exe`, шейдеры компилируются в `Shaders/Phong_VS.cso` и `Phong_PS.cso`
и загружаются через `D3DReadFileToBlob`. Если нет — `Phong.hlsl` компилируется при запуске
через `D3DCompileFromFile`.

Управление: ЛКМ + мышь — камера, колесо/W/S — зум, F — каркас, Space — пауза вращения, Esc — выход.

## Соответствие заданиям

**Part One** — `Window.*` (класс окна, регистрация, оконная процедура, цикл `PeekMessage`),
`InputDevice.*` (RawInput для клавиатуры и мыши).

**Part Two** — `GameTimer.*` (Reset/Start/Stop/Tick, TotalTime без пауз),
`D3DApp.*` (Device с откатом на WARP, Fence/Flush, очередь/аллокатор/список команд,
SwapChain, RTV/DSV, Viewport/Scissor, очистка бэкбуфера).

**Part Three** — `shaders/Phong.hlsl` (освещение по Фонгу), константный буфер (256 байт, Map),
RootSignature с таблицей дескрипторов CBV, PSO, input layout, vertex/index буферы
через upload-кучу, куб (`Geometry.h`), загрузка `.obj` (бонус).
