# PS3 Discord RPC

Простая прога на C++ которая показывает статус вашей PlayStation 3 в Discord Rich Presence

<p align="center">
  <img src="f8b8hqk.png" width="310" alt="Discord" />
  &nbsp;&nbsp;&nbsp;
  <img src="8nndwr9.png" width="380" alt="PS3 Discord RPC" />
</p>

## Что умеет

- авто режим сам подтягивает игру Title ID обложку и температуры CPU и RSX по локалке через webMAN MOD (`http://<IP_PS3>/cpursx.ps3`)
- ручной режим база на 135+ игр PS3 с поиском на русском и английском свои игры можно сохранять в `my_games.txt`
- обложки грузит сам с GameTDB подбирает регион

## Запуск

1. открыть `PS3DiscordRPC.exe` когда уже запущен discord
2. нажать Портал Discord создать приложение в [Discord Developer Portal](https://discord.com/developers/applications) и вставить оттуда `Application ID`
3. выбрать режим
   - авто вписать локальный IP консоли с webMAN MOD и нажать Проверить
   - ручной выбрать игру из списка или вбить название и Title ID самому
4. нажать Запустить RPC

## Сборка

нужен Visual Studio (MSVC) и CMake

```powershell
cmake -S . -B build
cmake --build build --config Release
```

готовый exe появится в `build\Release\PS3DiscordRPC.exe`

тесты запускаются так

```powershell
.\build\Release\ps3_rpc_tests.exe
```

Если нашли баг или есть идеи пишите в [Issues](https://github.com/Whatox/ps3-rpc/issues)
