# Установка MiniCRM на Astra Linux

Соберите пакет в самой Astra Linux (на целевой версии x86_64), чтобы выбрать её версии Qt и системных библиотек. Для сборки нужны CMake ≥ 3.21 и системный Qt ≥ 6.4.

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-qpa-plugins dpkg-dev
bash packaging/linux/build-deb.sh "$HOME/minicrm-packages"
sudo apt install "$HOME/minicrm-packages/minicrm_1.0.0-1_amd64.deb"
```

Запуск: MiniCRM в меню приложений или `MiniCRM` в терминале рабочего стола. Чтобы использовать SQL-подключение, установите `libqt6sql6-psql`, если APT не установил его автоматически. PostgreSQL-сервер и Ollama в пакет не входят. Для установки без интернета заранее подготовьте зависимости из репозитория той же версии Astra; сам пакет их не содержит.

Удаление: `sudo apt remove minicrm`. Установка/удаление не меняют базу PostgreSQL, файлы и настройки пользователя.
