# ОС · Вариант 15 · First Fit и Buddy System

Аллокаторы на C11 управляют пулом из mmap. Проект собирается из каталога, где лежит CMakeLists.txt. Для сборки нужны CMake 3.20 или новее, компилятор C11 и системный инструмент сборки (Make или Ninja). Проверено на macOS и Linux.

## Сборка, тесты и демонстрация

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/demo
```

Команды рассчитаны на одноконфигурационный генератор. По умолчанию собираются статическая библиотека allocator, демонстрация demo, программа измерений benchmark и тесты test_allocator. CTest запускает проверки аллокаторов и демонстрацию. В последней строке каждого метода ожидаются 0, 0, 1024, 1024 и 1. Это объём данных, занятые байты, свободная память, крупнейший свободный блок и число свободных блоков.

## Измерения

```sh
cmake --build build --target experiment
```

Цель использует Python 3 со стандартной библиотекой. Новые измерения, сводка и графики заменяют results/raw.csv, results/raw.summary.csv и results/raw.svg после успешной обработки. Для вывода только CSV выполните ./build/benchmark. Файлы results/linux.* содержат исходный эксперимент из отчёта. Чтобы заново построить сводку и график этой серии, выполните python3 scripts/summary.py results/linux.csv.

Для сравнения используйте Release. Время операций зависит от платформы и нагрузки. Размеры заголовков могут различаться между macOS и Linux. При повторном прогоне через CMake в Linux все показатели, кроме времени, сверены с исходными данными. Протокол находится в results/cmake-linux.log.

## Санитайзеры и статический анализ

```sh
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build build-san --parallel
ctest --test-dir build-san --output-on-failure
cmake --build build --target analyze
```

В build-san включены AddressSanitizer и UndefinedBehaviorSanitizer. Для исключения случайных замеров с инструментированием цель experiment в этой конфигурации отключена. Для цели analyze нужен Clang в PATH. Она проверяет шесть файлов C. В GitLab МАИ анализ Svace запускается через подключённый шаблон для CMake.

| Проверка | Снимок Svacer | Предупреждения | Журналы |
|---|---|---|---|
| [Первая](https://gitlab.mai.ru/svace_test/student-mvpanarin/-/jobs/151868) | 6d132976 | 2 INTEGER_OVERFLOW, 1 LOCAL_VAR.HUGE | [Выдержки](results/svace/6d132976.txt) |
| [Повторная](https://gitlab.mai.ru/svace_test/student-mvpanarin/-/jobs/151869) | 86ad135f | 0 | [Выдержки](results/svace/86ad135f.txt) |

Обе проверки охватили шесть единиц трансляции. Результаты загружены в проект Svacer svace-test-student-mvpanarin, ветка main. Разбор изменений приведён в разделах 5.3 и 5.4 и приложении В отчёта.

Makefile оставлен для совместимости. Его команды вызывают CMake и CTest. Исполняемые файлы находятся в build и build-san.

## Linux через Docker

После сборки образа os-15:cmake можно запустить демонстрацию. Для демонстрации достаточно первой команды.

```sh
docker run --rm --network none os-15:cmake
docker run --rm --network none os-15:cmake ctest --test-dir build --output-on-failure
docker run --rm --network none os-15:cmake ./build/benchmark > results/docker.csv
python3 scripts/summary.py results/docker.csv
```

После изменения исходников пересоберите образ. На этом Mac проверена сборка на базе образа лабораторных работ. Для установки CMake используются пакеты Debian.

```sh
docker build --build-arg BASE_IMAGE=codex-oslabs-check:local -t os-15:cmake .
```

На другой машине без образа лабораторных работ команда docker build -t os-15:cmake . использует базовый gcc:14-bookworm. Для скачивания образа и пакетов нужен доступ к сети.

## Интерфейс и ограничения

- include/allocator.h задаёт общий интерфейс. Вызывающая сторона хранит дескриптор Allocator вне пула, получает память через map_pool и передаёт её allocator_init. Возврат 0 означает успех. Для обоих методов выбран одинаковый размер пула, равный степени двойки. Пул должен вмещать заголовок и две ссылки и иметь выравнивание max_align_t.
- allocator_alloc возвращает выровненный адрес либо NULL при нулевом размере, слишком большом запросе или нехватке места.
- allocator_free принимает NULL или ещё не освобождённый указатель этого же аллокатора. Повторное освобождение и передача чужого адреса нарушают контракт. Аллокаторы рассчитаны на один поток.
- allocator_stats обходит физические блоки. После завершения работы unmap_pool возвращает весь пул ОС. При переинициализации все прежние указатели теряют силу.
- src/first_fit.c хранит свободные блоки по возрастанию адресов. src/buddy.c использует двусвязные списки по порядкам размера. src/internal.h содержит общие операции со списками. Заголовок хранит размер блока и размер запроса. Для свободного блока размер запроса равен нулю, а ссылки занимают начало свободной области.
- tests/test.c проверяет заполнение, выравнивание, повторное использование, слияние, выбор блока и сохранность данных. src/benchmark.c задаёт нагрузки. scripts/summary.py строит сводку и графики.

[Методика и выводы](report/experiment.md) · [Графики Linux](results/linux.svg) · [Сводка Linux](results/linux.summary.csv)

[Отчёт PDF](report/OS-15.pdf) · [Отчёт DOCX](report/OS-15.docx)
