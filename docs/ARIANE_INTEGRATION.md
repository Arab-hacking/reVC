# Интеграция Ariane с reVC

reVC поддерживает быстрый запуск [Ariane](https://github.com/Dryxio/ariane) — отдельного редактора карт для GTA III, Vice City и San Andreas. Нажмите **F6** в игре, чтобы открыть редактор. reVC передаёт ему рабочую директорию игры, чтобы Ariane мог найти файлы Vice City.

Ariane не встраивается в окно/рендерер reVC: это самостоятельное приложение на базе отдельной сборки librw. Для работы редактора по-прежнему нужны совместимые файлы GTA Vice City. Возможности `ariane.asi` (Test in Game и Hot Reload) — отдельная функция Ariane и не включаются этим запуском.

## Установка

1. Установите Ariane, следуя инструкциям в [официальном репозитории](https://github.com/Dryxio/ariane).
2. Поместите `ariane.exe` (Windows) или `ariane` (Linux/macOS) рядом с исполняемым файлом reVC, в подкаталог `ariane/` или `tools/ariane/` относительно рабочей директории игры.
3. Запустите reVC из директории игры и нажмите **F6**.

Если Ariane установлен в другом месте, задайте переменную окружения `ARIANE_PATH`, указав полный путь к исполняемому файлу. При нажатии F6 игра покажет уведомление об успешном запуске или о том, что редактор не найден.

Пример для Linux/macOS:

```sh
ARIANE_PATH="/path/to/ariane" ./reVC
```

Пример для Windows PowerShell:

```powershell
$env:ARIANE_PATH = "C:\Tools\Ariane\ariane.exe"
.\reVC.exe
```
