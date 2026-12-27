# inh Desk / ARM64 — разработка Win16-совместимой среды

Цель: независимая нативная ARM64 ОС с совместимостью Win16 (не бинарная копия Microsoft Windows 3.1; x86-16 код гостевых программ исполняется интерпретатором). Исторические исходники Microsoft/IBM не использовались.

## Текущий выпуск M5 Classic (27 декабря 2026)

**[M5: проверенные исходники и ISO](m5/README.md)** · [ISO.gz](m5/dist/inh-desk-arm64-m5.iso.gz) · [Исходники ZIP](m5/dist/inh-Desk-M5-Classic-source.zip).

Классический нативный рабочий стол 640×480: Program Manager, Main/Accessories, перекрывающиеся окна, File Manager, восемь собственных NE EXE, Calculator, Clock/Stopwatch, Notes. [Реальный тест Fusion M5](m5/evidence/real-Fusion-M5.txt): мышь, вычисления 56/9, монотонный секундомер, сохранение и чтение NOTES.TXT через File Manager, F10. Это функциональный прототип, не пиксельно точное воспроизведение Windows и не полная Win16 совместимость. Импорт оригинальных ресурсов для локальных сборок — отдельная задача; в публичных исходниках их нет.

## Предыдущий выпуск M4 (27 декабря 2026)

**[M4: исходники, проверенные ISO/VMDK и инструкции](m4/README.md)** · [ISO.gz](m4/dist/inh-desk-arm64-m4.iso.gz) · [VMDK.gz](m4/dist/inh-Desk-M4.vmdk.gz) · [Исходники ZIP](m4/dist/inh-Desk-M4-public-source.zip).

На реальном MacBook Air M5 в Fusion успешно проверены обе формы загрузки, управление мышью, клавиатура, NOTES и безопасное выключение. Отдельный тестовый Win16App 1.4 прошёл меню/About/Alt+A и exit0. [Отдельный защищённый тест Fusion](m4/evidence/real-Fusion-persistence-experimental.txt) записал и восстановил LOG.TXT после холодной загрузки только с новым, специально отмеченным 1 МБ VMDK; обычный M4 остаётся RAM-only. M5 classic GUI разрабатывается отдельно.

## Предыдущий выпуск: M3.4 (27 декабря 2026)

**[Скачать проверенный ARM64 ISO для VMware Fusion](m34/dist/inh-desk-arm64-m34-fusion.iso.gz)** · [Инструкции и исходники](m34/README.md) · [Протокол испытаний на MacBook Air M5](m34/evidence/real-Fusion-acceptance.txt).

В одной нативной ARM64 сборке объединены собственный MMU, GICv3 IRQ, SATA CD/ISO9660, x86-16 интерпретатор, Win16 API, Program Manager и USB-клавиатура. На физическом M5 в Fusion вручную выбраны и штатно выполнены BITS, DECI, FILEPROB, GDITEST и MSGDEMO; Shift+A дошёл до гостевой программы, F10 завершил рабочий стол. В QEMU подтверждены также мышь и GICv2. **В Fusion мышь пока не подтверждена; FILEPROB в этом ISO использует временный RAM FAT.** Отдельные [проверки постоянного хранилища](modules/persist/README.md) не означают, что оно интегрировано в этот выпуск.

**[M4: проверенные промежуточные этапы](m4-milestones/README.md)**: реальная мышь и запуск с SATA VMDK в Fusion на M5, независимое Win16-приложение с About/Alt+A, NOTES и постоянное хранение на выделенном тестовом диске в QEMU. Это отдельные проверенные сборки; объединённый выпуск готовится. **M5** — классический оконный интерфейс 640×480. Полная совместимость Windows 3.1 не заявляется.

## Предыдущие проверенные этапы

- **[M1.4](m14/README.md)** ([ISO.gz](m14/dist/inh-desk-arm64-m14.iso.gz)): GICv2/GICv3. На физическом MacBook Air M5 в Fusion получены два настоящих таймерных IRQ (PPI 27), EOI и последующий BRK подтверждены. [Фактические показания](m14/FUSION.md); 13 сценариев QEMU.
- **[M2.2](m22/README.md)** ([ISO.gz](m22/dist/inh-desk-arm64-m22.iso.gz)): три NE из FAT, гостевой RegisterClass/CreateWindow и WndProc, WM_PAINT/WM_CHAR/WM_QUIT. Успешная оптическая загрузка в ARM64 QEMU и Fusion; в этом образе клавиша тестово подставлена.
- **[M2.3](m23/README.md)** ([ISO.gz](m23/dist/inh-desk-arm64-m23.iso.gz)): настоящее USB HID после ExitBootServices и собственной TTBR0, Shift+A → guest WM_CHAR 0x41, a → 0x61, exit 77. Проверено в QEMU ARM64 с выделенным qemu-xhci, **не в Fusion**.
- **[SATA CD probe](modules/ahci/README.md)** ([ISO.gz](modules/ahci/dist/inh-desk-ahci-probe.iso.gz)): собственный драйвер AHCI/ATAPI после EBS прочитал ISO9660 и запустил оригинальный PROBE.EXE с виртуального SATA CD. PASS в VMware Fusion на M5. Только чтение CD; запись на диск не реализована.
- [Протокол второй волны Fusion](docs/FUSION-WAVE3.md).

Эти исторические сборки предшествуют объединённой M3.4; результаты каждой относятся только к её собственному ISO.

## Предыдущая версия M2.1

**[M2.1](m21/README.md)** ([ISO.gz](m21/dist/inh-desk-arm64-m21.iso.gz), [фактический экран](m21/evidence/kernel.png)): два оригинальных Win16 NE EXE запускаются из 128 КиБ RAM FAT12 после выхода из UEFI и перехода на собственный MMU. 180 x86-инструкций, 28 вызовов KERNEL/USER/GDI, реальные файловые операции, ресурсы, графика; 129 600 пикселей совпали с хостовым эталоном. Повторяемая сборка и повреждённый NE проверены. [Лог запуска](m21/evidence/serial.log). RAM FAT не сохраняется после перезапуска, HWND/HDC выдаёт доверенный загрузчик, таймер пока polling; GICv2 IRQ находится в отдельном M1.3. M2.1 проверен в QEMU ARM64/AAVMF и успешно загрузился в VMware Fusion на физическом MacBook Air M5: все статусы и рисунок гостя подтверждены визуально. [Протокол Fusion](docs/FUSION-M5-2026-12-27.md).

## Новые независимые компоненты

- [Universal NE launcher](modules/launcher): перечисление каталогов и EXE, выбор пути, загрузка (FAT12/16), bounded execution, очистка; 43 теста на хосте, санитайзерах и ARM64 QEMU. Графический запуск и физический диск ещё не интегрированы в этот модуль; см. новые отдельные пробы.

- [ISO9660](modules/iso9660), [ISO launcher](modules/launcher_iso): чтение внешнего CD/диска и настоящий запуск NE по пути.
- [USER messages](modules/user_msg): гостевые оконные процедуры, очередь сообщений и новый MSGDEMO.
- [x86plus](modules/x86plus): 8 новых инструкций, 215 040 сравнений с настоящим x86-64.
- [input](modules/input): USB boot HID keyboard/mouse и xHCI с внешним вводом в QEMU (узко валидированный контроллер).
- [AHCI](modules/ahci): безопасное чтение SATA/ATAPI, отдельный Fusion probe.

## Этапы и результаты

- **[M0.1](docs/M01.md)**: интерактивный рабочий стол UEFI проверен на VMware Fusion на MacBook M5. [ISO.gz](dist/inh-desk-arm64-m01.iso.gz).
- **[M1.0](m1/README.md)**: ExitBootServices и переход к собственному коду ядра. [ISO.gz](m1/dist/inh-desk-arm64-m1.iso.gz).
- **[M1.1](m11/README.md)**: собственные векторы исключений, BRK/ERET и таймер (QEMU ARM64). [ISO.gz](m11/dist/inh-desk-arm64-m11.iso.gz).
- **[M1.2](m12/README.md)**: собственные таблицы страниц, W^X, framebuffer и проверка отрицательных сценариев (QEMU ARM64). [ISO.gz](m12/dist/inh-desk-arm64-m12.iso.gz).
- **[M1.3](m13/README.md)**: два реальных IRQ таймера GICv2, IAR/EOI/ERET, безопасные GICv3/PPI/timeout сценарии (QEMU ARM64). Fusion: ядро PASS, реальный IRQ SKIP, платформа GICv3. [ISO.gz](m13/dist/inh-desk-arm64-m13.iso.gz).
- Компоненты: [FAT12/16](modules/fat), [NE loader](modules/ne), [x86-16 CPU](modules/x86), [KERNEL Win16](modules/win16), [окна / raster](modules/window), [scheduler](modules/tasking).
- [Сквозной тест](modules/integration): оригинальный Win16 NE EXE, 14 гостевых инструкций, 2 импорта, 5 квантов, проверка гостевого стека и пикселей. Хост и freestanding ARM64 QEMU PASS. Это самостоятельный тест модулей, а не утверждение, что M1.2 уже запускает приложения.

M1.1/M1.2 ещё не запускались на Fusion. Распакуйте ISO.gz (`gunzip -k файл.iso.gz`) и сверяйте контрольную сумму исходного ISO. **[M2.0](m2/README.md)**: оптическая загрузка ARM64, ExitBootServices, свой MMU, исполнение оригинального NE EXE и вывод окна; 129 600 пикселей совпали с эталоном. [ISO.gz](m2/dist/inh-desk-arm64-m2.iso.gz). Протестировано в QEMU ramfb; Fusion не проверен. Новые автономные модули: [app runtime](modules/app), [File API](modules/fileapi), [USER/GDI](modules/usergdi), [Resources](modules/resapi), [NE File API end-to-end](modules/app-filetest), [NE USER/GDI end-to-end](modules/app-gditest), [NE resources end-to-end](modules/app-restest). [Матрица совместимости и следующие рубежи](docs/COMPATIBILITY.md). Полноценная совместимость приложений, устройства, DOS, полноценные Win16 API и оконные сообщения ещё не завершены.

## Историческая документация M0.1
**Framebuffer correction:** см. [M0.1](docs/M01.md) и фактические скриншоты двух QEMU-путей в `evidence/`. Исторические результаты первоначального M0 не являются тестами текущего ISO.

Независимая экспериментальная ветка проекта `tranzistrina/win`. Цель проекта — собственная ARM64-среда с проверяемой совместимостью с документированным Win16 API. **Этот образ — только M0: загрузка и интерактивный рабочий стол на сервисах UEFI. Это не порт готовой Windows, не Microsoft Windows, не самостоятельное ядро и не среда запуска Win16-приложений.**

## Историческая инструкция M0.1 для Mac с Apple silicon

Для актуальной сборки M3.4 используйте [отдельную инструкцию](m34/README.md), а не M0.1 ниже.

1. Скачайте `out/inh-desk-arm64.iso` (в комплекте также есть SHA-256). На macOS: `cd out && shasum -a 256 -c SHA256SUMS`, если рядом лежат оба файла из ведомости.
2. Создайте **новую пустую** ARM64-ВМ в VMware Fusion. Если доступен выбор семейства, используйте **Other / Other 64-bit Arm** или его эквивалент. Не используйте Easy Install / установщик Windows. Нужна загрузка **UEFI**, Secure Boot для **этой тестовой ВМ** выключен (EFI-программа не подписана). Не меняйте параметры безопасности macOS.
3. Подключите ISO как виртуальный CD/DVD, с подключением при включении. У рабочего стола нет установщика и ему не нужен виртуальный системный диск. 1–2 vCPU и 512 МБ RAM достаточно для демо; на эталонном виртуальном стенде используется 256 МБ.
4. Включите ВМ. При необходимости выберите EFI CD/DVD в меню прошивки. Если видна EFI Shell, выберите файловую систему CD через `map -r`, затем запустите `\EFI\BOOT\BOOTAA64.EFI` на нужном `fsN:`. На экране должно появиться **inh Desk / Workbench**.
5. Нажмите внутрь окна ВМ: **Tab** переключает System info → Notes → Tally, **Esc** или **F1** открывает меню. В меню стрелки и Enter или цифры 1–5. В Notes работает печатный ASCII и Backspace, до 120 символов в памяти; в Tally стрелки вверх/вниз или +/− меняют значение, 0 обнуляет. Для выхода или перезапуска требуется отдельный Enter; Esc отменяет. Образ ничего не устанавливает и не записывает на гостевой диск.

### Что именно загружается

На оптическом диске находится стандартная EFI-запись El Torito с FAT16-образом и `EFI/BOOT/BOOTAA64.EFI`; для ручного запуска размещена также идентичная копия прямо в дереве ISO9660. Исполняемый файл PE32+, Machine AA64, subsystem EFI Application. Рабочий стол и взаимодействие с UEFI написаны на фристендинг-C; шрифт и графика целиком свои. Экран выводится через GOP, клавиши читаются через Simple Text Input. Ни QEMU, ни DOS, ни x86-код исторической ОС **не входят** в гостевой образ. Стандартная подпись MZ в заголовке PE не означает запуск DOS. Визуальный текст демо на английском.

В M0 нет `ExitBootServices`, собственной виртуальной памяти/IRQ, файлового менеджера, дискового драйвера, Win16 API, NE loader, запуска чужих приложений или сохранения заметок. Сведения о текущем экране и названии прошивки берутся из UEFI, а не зашиты под конкретный гипервизор. Поддержка GOP и ввод с клавиатуры зависят от прошивки. Загрузка в QEMU не считается проверкой VMware Fusion. Дальнейшие уровни совместимости и критерии приёмки описаны в [ROADMAP](docs/ROADMAP.md).

## Сборка и проверка

Рабочий набор на Debian 13: clang и LLD **19.1.7**, xorriso **1.5.6**, Python 3 (производственный скрипт использует только стандартную библиотеку). FAT-образ формируется из байтов без mount/loop-устройства и привилегий. Для сборки подходит обычный пользователь.

```sh
# Только если этих пакетов ещё нет:
sudo apt install clang-19 lld-19 xorriso python3
./tools/build.sh
python3 tests/verify.py out/inh-desk-arm64.iso
./tools/build.sh /tmp/inh-desk-check
cmp out/inh-desk-arm64.iso /tmp/inh-desk-check/inh-desk-arm64.iso
```

Переменные `CC`, `LINK`, `XORRISO`, `PYTHON` позволяют указывать абсолютные пути; по умолчанию проверяются перечисленные версии. `ALLOW_OTHER_TOOLS=1` — явный эксперимент, а не обещание совпадения байтов. В метаданных инструменты устанавливают фиксированную дату 2024-01-01. Это техническая дата для воспроизводимости, не дата создания проекта. В `out/` лежат ISO, EFI и контрольные суммы SHA-256 (это не цифровая подпись); команды сборки перезаписывают **исключительно одноимённые артефакты в выбранном каталоге**.

Референсный сквозной тест оптической загрузки (из каталога проекта):
```sh
sudo apt install qemu-system-arm qemu-efi-aarch64 python3-pil
python3 tests/qemu_smoke.py
```
Скрипт загружает именно ISO в виртуальном CD; не подменяет его `-kernel` или отдельным EFI-файлом. Создаёт временную копию UEFI VARS и убирает её после проверки. Гостевая сеть отключена, используются только файлы стенда. Для нестандартной установки: `--firmware DIR` (с `AAVMF_CODE.fd` и `AAVMF_VARS.fd`), `QEMU`, `QEMU_DATA_DIR`, при необходимости `QEMU_MODULE_DIR`. Логи и снимки реального экрана сохраняются в `evidence/`.

## Источники и лицензия

Для реализации использованы открытые интерфейсы [UEFI Specification](https://uefi.org/specifications) ([GOP и консоль](https://uefi.org/specs/UEFI/2.10/12_Protocols_Console_Support.html)), [формат Microsoft PE/COFF](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format) и публичный формат FAT. **Исторические исходники, бинарные файлы, шрифты или ресурсы Microsoft/IBM не использовались и не включены.** Названия третьих сторон упоминаются только для обозначения целевой совместимости. Собственные материалы распространяются по обычной [MIT](LICENSE); [NO_CLAUDE](NO_CLAUDE.md) — отдельная просьба автора, не дополнительное условие лицензии.



## M3 — unified ARM64 desktop (QEMU)

[Unified M3 source, tests and compressed boot ISO](m3/README.md): five original Win16 NE programs selected interactively, periodic GICv2/v3 hardware IRQs, SATA/ISO9660 read-only optical launch and real virtual USB keyboard in ARM64 QEMU. This unified image is not yet verified in VMware Fusion. [Separate crash-consistent persistence module](modules/persist/README.md) passed two independent QEMU boots; it is not integrated into the desktop ISO.


## M3.4 — first interactive desktop verified in VMware Fusion on Apple silicon

[Source and exact verified Fusion ISO](m34/README.md). In a real Fusion session on the MacBook Air M5, all five original NE programs were launched manually from the Program Manager: BITS 73, DECI 74, FILEPROB 42, GDITEST 37, MSGDEMO 77 after Shift+A; F10 produced the green safe-power-off screen. Mouse works in QEMU; Fusion mouse remains unverified. USB2 negotiated speed is now sampled after bounded port reset. This is still an experimental original ARM64 OS, not complete Windows 3.1 compatibility.
