# 🖥️ Esami Svolti — Sistemi Operativi

> **Solved practical exams for an Operating Systems course, in C**: concurrent programs with POSIX threads, signals, System V and POSIX semaphores and shared memory, buildable for POSIX (`make posix`) or WinAPI (`make winapi`, via Wine). Italian documentation.

![C](https://img.shields.io/badge/C-A8B9CC?logo=c&logoColor=black) ![POSIX](https://img.shields.io/badge/POSIX-pthreads%20%C2%B7%20semaphores-2e7d32) ![License](https://img.shields.io/badge/License-MPL--2.0-orange)

## 📌 Descrizione

Raccolta delle prove pratiche svolte per il corso di **Sistemi Operativi**. Ogni cartella contiene lo snapshot dell'esame: il file `prog.c` (con la traccia nel commento iniziale e la soluzione) e il `Makefile` fornito dall'ambiente d'esame. Gli header inclusi dal template coprono i temi del corso: **thread** (`pthread`), **segnali**, **semafori** (System V `sys/sem.h` e POSIX `semaphore.h`), **memoria condivisa** (`sys/mman.h`, `sys/ipc.h`) e I/O su file.

## 🛠️ Compilare ed eseguire un esame

```bash
cd esame-26-1-2024
make posix        # gcc prog.c -o prog -lpthread -Wall -Wextra -Werror -pedantic-errors
./prog
```

`make winapi` compila la variante WinAPI con `winegcc` (richiede Wine). Su `make` senza argomenti il Makefile stampa solo un promemoria dei due target.

## 📁 Struttura del repository

Una cartella per sessione d'esame, nominata come nelle prove originali (le date non hanno un formato uniforme):

```
.
├── esame-7-9-2021/                  ├── esame-14-07-23/
├── ESAMI-SO-14-6-2022/              ├── esame-22-9-23/
├── ESAMI-SO-20-7-2022-mattina/      ├── esame-26-1-2024/
├── ESAMI-SO-9-9-2022-pomeriggio/    ├── prova-pratica-05-09-25/
├── esame-22-09-22/                  ├── prova-pratica-19-09-25/
├── esame-27-01-23/                  ├── prova-pratica-21-01-26/
├── esame-1/                         └── prova-pratica-xx-6-2025/, prova-pratica-xx-07-25/
└── <ogni cartella>/ prog.c + Makefile   (alcune con prog1.c o message.c)
```

---

## ⚠️ Disclaimer

Le soluzioni presenti in questo repository sono state elaborate a scopo di **studio personale** e potrebbero contenere errori. Non è garantita la correttezza assoluta delle risposte. Si consiglia di utilizzarle come riferimento e confrontarle con il materiale ufficiale del corso.

---

## 📄 Licenza

Tutti i diritti riservati © — il contenuto di questo repository non può essere copiato, distribuito o utilizzato senza esplicito permesso dell'autore.

---

*Keywords: operating systems, exams, C, POSIX, pthreads, semaphores, shared memory, signals, concurrency, university, Linux.*
