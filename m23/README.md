# inh Desk M2.3: клавиатура USB → окно Win16 на ARM64

В этом **экспериментальном выпуске для QEMU** настоящая виртуальная USB-клавиатура
управляет Win16-программой. В M2.2 ядро заранее подставляло VK_A; в M2.3 эта
подстановка удалена из EFI. Без клавиши программа ждёт. Это не готовая замена
Windows 3.1 и не доказательство запуска M2.3 в VMware Fusion.

**Что попробовать:** загрузить `out/inh-desk-arm64.iso` в отдельную VM QEMU ARM64 с
UEFI, линейным framebuffer и выделенным `qemu-xhci` + `usb-kbd`; в окне с текстом
«MSGDEMO: PRESS SHIFT+A IN THE GUEST» нажать **Shift+A**. До нажатия уже видна
рамка, заливка и точка, нарисованные самим исходным демонстрационным Win16 EXE.
После нажатия приложение получает WM_CHAR, закрывает окно и выходит с кодом 77;
на общей странице появляется отпечаток его рисунка и принятый символ. Буква
в итоговой статусной строке выводится нативной оболочкой из результата Win16.

На Mac с VMware этот конкретный положительный тест **не выполнялся**. Привязка
M2.3 разрешает только виртуальный контроллер PCI 1b36:000d от QEMU. Устройства
других производителей она не сбрасывает. Это отдельный оптический образ; для
независимой проверки уже существующего этапа на Fusion сохранён M2.2.

### Проверка

```sh
sh tests/host_render.sh tests/guest-reference.ppm
sh tools/build.sh out
python3 tests/verify.py out/inh-desk-arm64.iso
python3 tests/qemu_kernel.py --input shift --out evidence/shift
M23_HOST_KEY=plain sh tests/host_render.sh plain-reference.ppm
python3 tests/qemu_kernel.py --input plain --reference plain-reference.ppm --out evidence/plain
python3 tests/qemu_kernel.py --input unplug --out evidence/unplug
python3 tests/qemu_kernel.py --input missing --out evidence/missing
```

QEMU AArch64 `virt`, EDK2/AAVMF, ramfb, отдельный SCSI CD-ROM, отдельный USB
контроллер (только клавиатура, **без дисков**), Python 3 и Pillow. Для пересборки:
Clang + LLD 19.1.7, xorriso 1.5.6. Если EDK2 в другом каталоге, передать
`--firmware /путь/к/AAVMF`. Полная QEMU-команда и хостовая QMP-эмуляция нажатия,
не требующая доступа к физической клавиатуре: `tests/qemu_kernel.py`.

| Проверка | Измеренный результат |
|---|---|
| Без нажатия | GetMessage остаётся в ожидании; до ввода все 10 584 пикселя 18×12 клиентской области в масштабе 7× совпадают с независимым рендером. |
| Shift+A | Хостовая QMP-команда задействует настоящий qemu-xhci. В USB видны usages E1 и 04 с модификатором 02. Один Shift не создаёт символа. Гость фиксирует WM_CHAR 0x41 и exit 77. |
| Простая a | Без Shift в Win16 приходит WM_CHAR 0x61 вместо 0x41. |
| Итоговый графический вывод | Все 129 600 пикселей области 480×270 на экране совпали с хостовым прогоном тех же трёх оригинальных Win16-программ. |
| Отрицательные тесты | Извлечение клавиатуры не подставляет символ; без выделенного контроллера отказ до ExitBootServices. |

Детали и ограничения: [docs/M2.3.md](docs/M2.3.md). [Скриншот гостя при ожидании](evidence/shift/waiting.png),
[финальный экран](evidence/shift/kernel.png) и [сырой UART](evidence/shift/serial.log).
Образ и исполняемый EFI: `out/SHA256SUMS`; файлы поставки: `MANIFEST.sha256`.
Обычная MIT и отдельное необязательное пожелание автора NO_CLAUDE.
