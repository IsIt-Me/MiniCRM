# Установщик MiniCRM для Windows x64

Дважды щёлкните MiniCRM-Setup-x64.exe. Установка выполняется для текущего пользователя, по умолчанию в %LOCALAPPDATA%\Programs\MiniCRM, с ярлыком в меню «Пуск». Удаление выполняется из списка установленных программ Windows; файлы клиентов, настройки, PostgreSQL и Ollama сохраняются. Серверы и модели в комплект не входят. Для PostgreSQL укажите свои параметры в «Настройки → Администрирование». Сборка не использует локальный заголовок localpostgresconfig.h.

Для воспроизведения сборки откройте x64 Developer PowerShell для Visual Studio с CMake и Ninja в PATH. Понадобятся Qt для MSVC с драйвером QPSQL, клиентские DLL PostgreSQL и [NSIS](https://nsis.sourceforge.io/Download):

    .\packaging\windows\build-release.ps1 -MakeNsis C:\NSIS\makensis.exe -QtRoot C:\Qt\qt\6.12.0 -PostgreSqlBin 'C:\Program Files\PostgreSQL\18\bin'

Результат: build/installers/MiniCRM-Setup-x64.exe. Для локальной проверки без записи в меню «Пуск» и реестр скрипт build-installer.ps1 принимает переключатель -Smoke. Сборка не подписана; для публичного распространения отдельно проверьте условия лицензий включённых библиотек и подпишите установщик.