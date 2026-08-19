# QMountManager

[![QMountManager](https://github.com/overlapped/QMountManager/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/overlapped/QMountManager/actions/workflows/build.yml)

**Qt-обертка для libmount с поддержкой сигналов/слотов и многопоточности**

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://isocpp.org/)
[![Qt6](https://img.shields.io/badge/Qt-6-green.svg)](https://www.qt.io/)

## 📋 Описание

`QMountManager` — это удобная библиотека для управления файловыми системами в Linux, написанная на C++ с использованием Qt и libmount. Она предоставляет простой API для монтирования, размонтирования и получения информации о файловых системах с поддержкой асинхронных операций и сигналов.

### Возможности

- 🔄 **Асинхронные операции** — монтирование/размонтирование не блокирует UI
- 📊 **Детальная информация** — размер, использование, тип ФС, опции
- 🔔 **Сигналы и слоты** — полная интеграция с Qt сигнал/слот механизмом
- 🧵 **Многопоточность** — все длительные операции выполняются в отдельном потоке
- 📁 **Работа с fstab** — чтение и парсинг /etc/fstab
- 🔍 **Автоматическое обновление** — следит за изменениями через QFileSystemWatcher
- 🎯 **Простой API** — интуитивно понятные методы

## 📦 Требования

- C++17 компилятор
- Qt6 (Core)
- libmount-dev (util-linux)

### Установка зависимостей (Debian/Ubuntu)

```bash
sudo apt update
sudo apt install build-essential cmake qtbase5-dev libmount-dev
