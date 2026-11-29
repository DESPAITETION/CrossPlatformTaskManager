# Кроссплатформенный диспетчер задач (C++17 / Qt / SQLite 3)

## Сборка и запуск на Windows 11 (в VS Code)
1. Установите **Qt6** (через Qt Online Installer: отметьте `Qt 6.x` -> `MinGW 64-bit` или `MSVC 2022 64-bit` и `CMake` / `Ninja`).
2. В **VS Code** установите расширения **C/C++** и **CMake Tools**.
3. Откройте папку `CrossPlatformTaskManager` в VS Code.
4. Внизу (или через `Ctrl+Shift+P` -> `CMake: Configure`) укажите путь к Qt (например, `CMAKE_PREFIX_PATH=C:/Qt/6.8.0/mingw_64`).
5. Нажмите `F7` (Build) и `Shift+F5` (Launch). Рядом с `TaskManager.exe` автоматически создастся `taskmanager.db`.

## Сборка и запуск на Astra Linux 1.7 (в VirtualBox)
Откройте терминал в виртуальной машине, перейдите в папку проекта и выполните:
```bash
sudo apt update
sudo apt install -y g++ make qtbase5-dev libqt5sql5-sqlite
qmake TaskManager.pro
make -j$(nproc)
./taskmanager
```
Для проверки завершения привилегированных процессов (PARSEC / root):
```bash
sudo ./taskmanager
```
