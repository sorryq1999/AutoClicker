# Автокликер

Простой и быстрый автокликер для Windows: мышь или клавиатура, настраиваемая скорость и своя горячая клавиша.
Одна программа ~100 КБ: без установки, без рекламы, без интернета. Исходный код открыт.

### ⬇️ [Скачать последнюю версию](../../releases/latest)

Скачайте `AutoClicker.zip`, распакуйте и запустите `AutoClicker.exe`.

<img width="560" height="760" alt="image" src="https://github.com/user-attachments/assets/26dfd0d1-d3cb-4e51-aa8e-c4fc3be59b29" />
<img width="556" height="746" alt="image" src="https://github.com/user-attachments/assets/50dad5a2-909f-4259-a7b2-4e1a5663c633" />



---

## Возможности

- **Скорость** — интервал (часы / минуты / секунды / миллисекунды) или «кликов в секунду», до ~1000 кл/сек
- **Случайный разброс** интервала ± мс
- **Удержание клика** — сколько мс кнопка остаётся нажатой (помогает, если игра «не видит» клики)
- **Мышь** (левая / правая / средняя) или **клавиша клавиатуры**, в том числе сочетания вроде `Ctrl+C`
- **Тип**: одинарный, двойной клик или **«Зажать»** — держать кнопку нажатой
- **Повтор**: N раз, в течение N секунд или до остановки
- **Позиция**: текущая или фиксированная точка экрана (выбирается кликом)
- **Горячая клавиша** — любая клавиша, сочетание, колёсико или боковые кнопки мыши (Mouse 4 / Mouse 5)
- **Режим запуска**: «нажал — вкл/выкл» или «кликает, пока держу клавишу»
- **Esc** — аварийная остановка
- Поверх всех окон, звук при старте/остановке, индикатор работы в заголовке
- Кнопка перезапуска от имени администратора (для игр, запущенных от администратора)
- Настройки сохраняются в `autoclicker.ini` рядом с программой
- Интерфейс на русском и английском: язык выбирается по Windows, переключается кнопкой в окне

## Если Windows показывает «Система Windows защитила ваш компьютер»

Программа не подписана платным сертификатом, поэтому Windows не знает её издателя.
Нажмите **«Подробнее» → «Выполнить в любом случае»**. Это нужно сделать один раз.

## Если не работает в игре

1. Поставьте **«Удержание»** 20–50 мс.
2. Если игра запущена от администратора — нажмите **«Запуск от админа»**.
3. Играйте в оконном режиме или «окно без рамки».
4. Игры с античитом могут блокировать любые эмулированные нажатия. Использование автокликера
   может нарушать правила онлайн-игр — на ваш страх и риск.

## Сборка из исходников

Нужен компилятор MinGW-w64 (на Linux: `sudo apt install mingw-w64`):

```sh
sh build.sh
```

Готовый файл появится в `build/AutoClicker.exe`. При публикации нового релиза на GitHub
программа собирается автоматически (см. `.github/workflows/build.yml`).

---

## English

**Free, lightweight auto clicker for Windows.** Single ~110 KB portable `.exe`: no installer, no ads, no internet access. Open source (C / Win32 API).
The interface is available in **English and Russian** (picked automatically from your Windows language, switchable in the window).

### ⬇️ [Download the latest version](../../releases/latest)

Download `AutoClicker.zip`, unzip it and run `AutoClicker.exe`.

**Features**
- Interval (h / min / sec / ms) or clicks per second, up to ~1000 CPS, optional random offset
- Click hold time — helps when a game ignores instant clicks
- Mouse (left / right / middle) or any keyboard key, including combos like `Ctrl+C`
- Single click, double click or **Hold down** (keeps the button pressed)
- Repeat N times, for N seconds or until stopped
- Current cursor position or a fixed point picked on screen
- Hotkey: any key or combo, **mouse wheel or side buttons (Mouse 4 / Mouse 5)**
- **Press to toggle** or **hold to click** activation
- Esc emergency stop, always on top, sound, running indicator, "Run as admin" button

**"Windows protected your PC"?** The app isn't signed with a paid certificate. Click **More info → Run anyway**.

**Not working in a game?** Set hold time to 20–50 ms, run as admin if the game runs as admin, use windowed / borderless mode.
Games with anti-cheat may block simulated input; using auto clickers may break the rules of online games.

## Лицензия

[MIT](LICENSE)
