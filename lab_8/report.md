# Лабораторная работа №8

**Доступность узлов и диагностика системных вызовов**

Панарин Максим Валерьевич

2-й курс МАИ

Дисциплина «Операционные системы и архитектура компьютера»

Вариант 15

## Цель

Контролировать доступность узлов распределённой системы, проверить изоляцию отказа и по `strace` связать действия программ с вызовами ядра.

## Задание и алгоритм

Вариант 15 сочетает дерево общего вида, асинхронное суммирование и проверку доступности `heartbit`. В этой версии работают команды `create id [parent]`, `remove id`, `exec id n k1 ... kn`, `heartbit time` и `exit`.

Контроллер передаёт интервал `time` в миллисекундах всем доступным узлам. Вновь созданные узлы тоже получают текущий интервал. Каждый узел периодически отправляет `BEAT` вверх по своему маршруту. Контроллер запоминает время последнего ответа по монотонным часам. Если ответа нет четыре интервала, он печатает уведомление один раз. После нового сигнала проверка для узла возобновляется.

~~~c
if (node->ready && !node->removed && !node->missed_beat &&
    now - node->last_beat >= 4 * (int64_t)controller->interval) {
    node->missed_beat = 1;
    printf("Heartbit: node %d is unavailable now\n", node->id);
}
~~~

После остановки промежуточного узла сообщения его поддерева перестают доходить до контроллера. Проверка маршрута учитывает доступность каждого предка. `waitpid` позволяет сразу обнаружить завершившийся рабочий процесс. Отсутствие периодических сообщений позволяет обнаружить также потерю связи с его потомками. По остальным маршрутам команды продолжают выполняться.

## Сборка и запуск

Требуется Linux с `pkg-config` и `libzmq3-dev`. Для диагностики нужен `strace`.

~~~bash
make
./controller
~~~

В первом терминале создайте узлы командами `create 10 -1`, `create 11 10`, `create 12 11` и `create 20 -1`. Включите проверку командой `heartbit 80`. Во втором терминале передайте в `kill -9` PID, напечатанный для узла 11 в вашем запуске. Проверьте `exec 10 2 6 7`, `exec 20 2 -1 3` и `exec 12 1 7`.

## Результат проверки отказа

~~~text
> create 10 -1
Ok: 415
> create 11 10
Ok: 418
> create 12 11
Ok: 421
> heartbit 80
Ok
> create 20 -1
Ok: 424
$ kill -9 418
> exec 10 2 6 7
Ok:10: 13
> exec 20 2 -1 3
Ok:20: 2
Heartbit: node 12 is unavailable now
Heartbit: node 11 is unavailable now
Оба уведомления получены за 0.311 с после kill -9.
> exec 12 1 7
Error:12: Node is unavailable
> create 13 11
Error: Parent is unavailable
> remove 10
Ok
> exec 20 1 42
Ok:20: 42
> exit
~~~

Перестали отвечать узлы 11 и 12. Контроллер получил ответы от родительского узла 10 и соседней ветви 20. После `exit` все оставшиеся рабочие PID и файлы сокетов были удалены.

## Диагностика системных вызовов

Эта часть включает материал практикума №1. Проверены программа с массивом, работы №2–4 и итоговая система. Запуски выполнены в Linux aarch64. Ключ `-f` включает трассировку дочерних процессов и потоков.

### Программа с массивом

~~~bash
printf '1000000\n' | strace -f -e trace=read,write,mmap,munmap -o /tmp/array.strace ./array_demo
~~~

Программа читает число элементов, заполняет массив значениями `i % 100`, вычисляет сумму и освобождает память. Для массива из миллиона целых библиотечная функция `malloc` получила память через `mmap`, а `free` освободила её через `munmap`. `read(0, ...)` прочитал вход, `write(1, ...)` вывел результат.

~~~text
617   read(0, "1000000\n", 4096)        = 8
617   mmap(NULL, 4001792, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0) = 0xffffb272f000
617   munmap(0xffffb272f000, 4001792)   = 0
617   write(1, "PID=617 n=1000000 sum=49500000\n", 31) = 31
~~~

### №2. Процессы и каналы

Из `lab_2` запустите `strace -f -o /tmp/lab2.strace ./parent`. Введите имя файла и несколько строк из примера в отчёте №2, затем завершите ввод через Ctrl+D.

В логе `pipe2` создаёт каналы, `clone` создаёт отдельный процесс, а `execve` запускает программу `child`. Родитель отправляет `Hello` по дескриптору 5. Потомок пишет эту строку в дескриптор 1, предварительно перенаправленный в выходной файл. `wait4` подтверждает завершение потомка со статусом 0.

~~~text
431   pipe2([4, 5], 0)                  = 0
431   pipe2([6, 7], 0)                  = 0
431   clone(child_stack=NULL, flags=CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID|SIGCHLD, child_tidptr=0xffff92c38fd0) = 432
432   execve("./child", ["child", "7"], 0xffffd949a268 /* 14 vars */ <unfinished ...>
431   write(5, "Hello\n", 6 <unfinished ...>
432   write(1, "Hello\n", 6)            = 6
431   <... wait4 resumed>[{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 432
~~~

### №3. Потоки

~~~bash
strace -f -o /tmp/lab3.strace ./cards -n 100000 -t 2
~~~

В логе признак `CLONE_THREAD` показывает, что `pthread_create` создаёт потоки одного процесса. Возвращаемые идентификаторы совпадают с TID, которые программа получает через `gettid`.

~~~text
444   clone(child_stack=0xffffa3aeea80, flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|CLONE_SYSVSEM|CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_CLEARTID, parent_tid=[445], tls=0xffffa3aef8c0, child_tidptr=0xffffa3aef270) = 445
445   gettid()                          = 445
444   clone(child_stack=0xffffa32dea80, flags=CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|CLONE_SYSVSEM|CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_CLEARTID, parent_tid=[446], tls=0xffffa32df8c0, child_tidptr=0xffffa32df270) = 446
446   gettid()                          = 446
~~~

### №4. Файловое отображение и синхронизация

Из `lab_4` запустите `strace -f -o /tmp/lab4.strace ./parent` на том же вводе, что и №2. `openat` открывает временный файл, `ftruncate` задаёт его размер. `mmap` с `MAP_SHARED` отображает один файл в оба процесса по их собственным виртуальным адресам. `futex` в логе соответствует ожиданию или пробуждению на семафоре, когда программе требуется помощь ядра.

~~~text
438   openat(AT_FDCWD, "/tmp/oslab4-Y5napG", O_RDWR|O_CREAT|O_EXCL, 0600) = 4
438   ftruncate(4, 80)                  = 0
438   mmap(NULL, 80, PROT_READ|PROT_WRITE, MAP_SHARED, 4, 0) = 0xffff9c373000
439   mmap(NULL, 86, PROT_READ, MAP_SHARED, 4, 0) = 0xffff816ec000
439   futex(0xffff816ed020, FUTEX_WAKE, 1 <unfinished ...>
438   <... wait4 resumed>[{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 439
~~~

### №8. Транспорт ZeroMQ

~~~bash
printf 'create 10 -1\ncreate 11 10\nexec 11 3 1 2 3\n' |
    strace -f -e trace=process,bind,connect,listen,sendto,recvfrom,unlink -o /tmp/lab8.strace ./controller
~~~

`bind` регистрирует локальные сокеты, `connect` подключает узлы к сокетам родителей в дереве. В трассе контроллер открывает путь с окончанием `/0`, первый узел подключается к нему, второй — к сокету первого узла. В полном логе также видны передача сообщений через `sendto` и `recvfrom` и завершение рабочих процессов через `kill` и `wait4`.

~~~text
622   bind(9, {sa_family=AF_UNIX, sun_path="/tmp/oslab-nodes-d4mmsq/0"}, 27) = 0
625   bind(9, {sa_family=AF_UNIX, sun_path="/tmp/oslab-nodes-d4mmsq/625"}, 29) = 0
627   connect(11, {sa_family=AF_UNIX, sun_path="/tmp/oslab-nodes-d4mmsq/0"}, 27) = 0
628   bind(9, {sa_family=AF_UNIX, sun_path="/tmp/oslab-nodes-d4mmsq/628"}, 29) = 0
630   connect(11, {sa_family=AF_UNIX, sun_path="/tmp/oslab-nodes-d4mmsq/625"}, 29) = 0
~~~

Вывод этого запуска.

~~~text
Ok: 625
Ok: 628
Ok:11: 6
~~~

## Вывод

Периодические сообщения выявили недоступное поддерево, а работа соседних маршрутов сохранилась. Трассировка связала наблюдаемое поведение с конкретными вызовами ядра для процессов, потоков, общей памяти и локальных сокетов.
