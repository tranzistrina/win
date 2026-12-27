# inh Desk ARM64 — M1.3: реальные архитектурные IRQ таймера

**Независимый нативный ARM64 kernel bootstrap. Не Microsoft Windows, не Win16-compatible OS.** Предыдущие этапы M0.1, M1.0, M1.1, M1.2 сохранены отдельно. M2 и scheduler интегрируются отдельно: этот ISO проверяет IRQ и базовые системные инварианты. Исторический код/бинарники Windows и IBM не использовались.

## Что реализовано

- Как в M1.2, AArch64 `BOOTAA64.EFI` загружается с El Torito ISO; завершаются Boot Services; ядро EL1 переходит на собственный стек, таблицу исключений VBAR_EL1, свои 4-КиБ page tables TTBR0 (с сохранением валидированных TCR/MAIR/SCTLR). Проверяются guard VA0 и запрет записи в код; отдельные BRK/ERET тесты до и после MMU.
- `src/gic_acpi.h` до ExitBootServices находит опубликованные firmware ACPI RSDP/XSDT, проверяет signatures, lengths, checksum, парсит MADT/APIC GICC/GICD records и GTDT Virtual EL1 timer PPI. Принимает только один GICD с заявленной версией 2, ровно один включённый GICC, совпадение MPIDR текущего CPU, PPI в диапазоне 16–31, level-triggered, корректные флаги, неперекрывающиеся 4-КиБ выровненные GICD/GICC диапазоны. Не использует угаданных MMIO-адресов или hardcoded timer IRQ.
- M1.2 MMU дополняется только двумя обнаруженными GIC Device MMIO страницами. Перед commit проверяются старые identity/writable translations, device memory attribute и новые leaf descriptors; после commit — соответствующие translations. При неподдерживаемом ACPI/GIC config эта ветка не мапит и не читает GIC MMIO.
- `src/gic_runtime.h`: строго ограниченный backend GICv2, PIDR2 arch=2, GICD_TYPER один CPU и без SecurityExtn. IRQ маскируются, предыдущая distributor/CPU interface state гасится, отключаются и очищаются доступные PPI/SPI, очищается SGI pending (SGI могут быть аппаратно fixed-enabled, но peer CPU нет). Выбирается только подтверждённый Virtual EL1 timer PPI. Проверяются priority mask, trigger mode и readback enabled PPI/SPI. Не пытается программировать GICv3 или Secure/nonsecure group aliases.
- В собственном векторе EL1 slot 5 (current EL using SPx IRQ) сохранение x0–x30 и системного exception frame, как в M1.1. Приходит **аппаратно доставленное в госте** timer IRQ, читается GICC_IAR; ID проверяется против GTDT PPI, проверяются ENABLE/ISTATUS/IMASK и active bit. Таймер останавливается, PPI выключается, GICC_EOIR записывает точный IAR. Проверяется active bit 1→0, возврат через ERET оставляет IRQ замаскированным. Повторно разрешается только следующий однократный timer IRQ — всего два реальных IRQ. Не вызывается обработчик вручную из теста.
- После каждого события независимо подтверждается cleanup: timer disabled, DAIF.I masked, PPI enable/active/pending сброшены, CPU interface и distributor выключены. Ограниченный ожиданием тест обнаруживает отсутствие доставки; при неожиданном ID/векторе ядро безопасно disarm/mask и аварийно останавливается. На положительном пути после IRQ повторно проходит BRK/ERET. Диагностика — прямой framebuffer и raw PL011 UART из ACPI SPCR, без дальнейших UEFI I/O.

## Фактические acceptance tests

Стенд: QEMU 10.0.13 AArch64 `virt,accel=tcg,gic-version=2,secure=off`, один Cortex-A72 (TCG), 256 MiB, AAVMF/EDK2 2025.02, ramfb, виртуальный CD-ROM без подключённого системного диска и без сети. Синтетическая отрицательная GICv3 VM использует тот же опубликованный ISO. VM-адреса ниже наблюдались именно в данном запуске, не являются заданными в коде.

| Проверка | Реальный результат |
|---|---|
| Строгая компиляция LLVM 19.1.7, независимый разбор El Torito/FAT16/ARM64 PE32+ | PASS |
| Свежая повторная сборка ISO и EFI | Байт-в-байт идентична |
| После ExitBootServices собственный TTBR0, guard VA0 fault, code write fault и память | PASS |
| ACPI MADT GICv2 с одной CPU | GICD=0x08000000, GICC=0x08010000, PIDR2 arch=2, TYPER=8 |
| GTDT virtual timer | PPI=27, flags=0 (level-triggered), CNTFRQ=62500000 Гц |
| IRQ #1 | IAR=27, CNTV_CTL=5, active перед/после EOI=1/0, 312500 → 330350 ticks (~5.29 мс), count=1, PASS |
| IRQ #2 | IAR=27, CNTV_CTL=5, active перед/после EOI=1/0, 1250000 → 1306816 ticks (~20.91 мс), count=2, PASS |
| IRQ disarm readback | PASS дважды |
| ERET и последующий BRK/ERET | PASS |
| Отрицательный тест 1: реальный GICv3 QEMU | reason=3, SKIP до GIC MMIO; MMU, BRK и masked timer остаются рабочими |
| Отрицательный тест 2: отдельный образ с некорректным PPI=32 | reason=5, SKIP до GIC MMIO; MMU, BRK и masked timer остаются рабочими |
| Отрицательный тест 3: отдельный образ с IMASK=1 и ожиданием IRQ | count=0, bounded timeout, DISARM STATE PASS; реальный IRQ обозначен FAIL, нормальный диагностический halt |
| Прямой framebuffer 800×600 и независимый сырой UART | PASS |

Финальный параллельный запуск всех четырёх сценариев — 4/4 PASS. Ранее два из четырёх параллельных запусков обнаружили гонку в **измерении** masked timer, унаследованном от M1.1: хост мог вытеснить vCPU между считыванием CNTVCT и обнаружением ISTATUS, что приводило к ложному измерению времени до истечения таймера. M1.3 теперь считывает CNTVCT после наблюдения ISTATUS. Логи первого сбоя сохранены в `evidence/pre-fix-race/`; исправленный финальный набор прошёл в тех же четырёх параллельных VM. IRQ PASS не заявлялся для двух первоначально остановившихся сценариев.

[Реальный screenshot](evidence/kernel.png), [stdout](evidence/kernel-test.txt), [raw serial](evidence/serial.log), [GICv3 skip](evidence/gicv3/test.txt), [invalid PPI](evidence/invalid-ppi/test.txt), [timeout](evidence/timeout/test.txt), [rebuild](evidence/rebuild.txt), [static ISO](evidence/layout.txt). Незначимое предупреждение об отсутствии необязательного x86 VBIOS ramfb не мешает нативной ARM64 загрузке.

## Воспроизвести

Требуются clang/LLD 19.1.7, xorriso 1.5.6, Python 3; для теста также QEMU ARM64, qemu-efi-aarch64 и Pillow. Сборка не использует архивы Windows и не требует монтирования дисков.

```sh
./tools/build.sh
python3 tests/verify.py
python3 tests/qemu_kernel.py   # cold boot CD via EDK2, QEMU GICv2 ramfb
# Тот же ISO, безопасный отказ неподдерживаемого GICv3:
python3 tests/qemu_kernel.py --gic-version 3 --expect-skip 3 --out /tmp/m13-gicv3
# Два test-only образа; НЕ основное ISO для запуска:
DESKFLAGS=-DM13_NEGATIVE_TEST ./tools/build.sh /tmp/m13-invalid-ppi
python3 tests/qemu_kernel.py --expect-skip 5 --iso /tmp/m13-invalid-ppi/inh-desk-arm64.iso --out /tmp/m13-invalid-ppi/evidence
DESKFLAGS=-DM13_NEGATIVE_TIMEOUT ./tools/build.sh /tmp/m13-timeout
python3 tests/qemu_kernel.py --expect-timeout --iso /tmp/m13-timeout/inh-desk-arm64.iso --out /tmp/m13-timeout/evidence
```

ISO SHA-256 `f13152ebdb8c09a0f98cee47a9584d7756930789c6af4cdef539d8fd4a19edca`. EFI SHA-256 `1f4f56153358dcbaf501db0a1073a4f69af3faa30dfa36ee7d89633945ab2985`.

## Ограничения

M1.3 не тестировался в VMware Fusion или на физическом Mac. Поддержка строго ограничена тем, что реально проверено: один EL1 CPU, GICv2 без SecurityExtn, корректно описанные ACPI GICD/GICC/GTDT, линейный GOP и поддерживаемая identity-mapped MMU конфигурация M1.2. На иной платформе GIC может быть пропущен до MMIO. GICv3 backend, redistributors, многопроцессорные CPU affinities, Secure Group 1 configuration и FDT-only detection **ещё не реализованы**. Нужен отдельный проверяемый этап GICv3 и Fusion. SGI могут быть fixed-enabled архитектурой; в проверенной системе нет другого CPU и не создаются SGI.

Это одноразовый реальный IRQ test backend: после двух IRQ ядро выключает контроллер/таймер. Не реализованы periodic preemption, context switches, scheduler integration, устройства ввода/диска, FS или Win16 API **в данном kernel-only этапе**. Для интеграции с отдельным scheduler нужно сделать IRQ handler передающим сохранённый trap frame диспетчеру; текущий строго ограниченный probe-entry сохраняет frame/возвращается в ту же задачу.

Обычная MIT, NO_CLAUDE — отдельная добровольная просьба автора. Публичные спецификации: [Arm Architecture Reference Manual](https://developer.arm.com/documentation/ddi0487/latest), [Arm Generic Interrupt Controller Architecture Specification v2](https://developer.arm.com/documentation/ihi0048/latest), [ACPI 6.5 Software Programming Model](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html), [UEFI](https://uefi.org/specifications).


## VMware Fusion / Apple silicon, 2026-12-27

Фактическая загрузка M1.3 на MacBook Air M5: ядро, MMU, BRK и masked timer PASS. Реальный IRQ SKIP (0 IRQ; GTDT PPI 27); лог VMware прямо подтверждает GICv3. Это ожидаемый отказ неподдерживаемой платформы, а не работающий GICv3. [Протокол теста](../docs/FUSION-M5-2026-12-27.md).
