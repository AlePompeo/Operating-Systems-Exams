/*VERSIONE ITALIANA
Scrivere un programma che riceva in input tramite argv[] le seguenti due stringhe:
1) numthreads in argv[1]
2) filename in argv[2]

Il programma deve creare (o troncare se gia’ esistente) il file filename.

Il programma deve poi attivare numthreads thread, ciascuno dei quali legge
indeterminatamente linee provenienti dallo standard input.

Quando numthreads linee sono state lette, una per ciascun thread,
esse devono essere scritte in ordine inverso rispetto alla loro immissione
da standard input all’interno del file dal nome filename. Ogni thread deve
eseguire la scrittura della sola linea da lui acquisita da standard input.

Quindi supponendo di avere numthreads indicante il valore 2, immettendo
da input le 4 linee L1, L2, L3 ed L4, queste dovranno comparire all’interno
del file filename nel seguente ordine: L2, L1, L4, L3.

L’applicazione dovra’ gestire il segnale SIGINT (o CTRL_C EVENT nel caso WinAPI)
in modo tale che quando il processo venga colpito esso dovra’ ripresentare su
suo standard output tutte le linee precedentemente da standard input recuperandole
dal file filename, ricostruendo l’ordine di arrivo di tali linee
cosi’ come immesse. Quindi considerando il precedente esempio l’arrivo
della segnalazione deve dar luogo ad una rilettura del file di accesso al file
filename in modo da ripresentare le linee L1, L2, L3 e L4 registrate su tale
file nell’ordine originario L1, L2, L3, L4.

In caso non vi sia immissione di dati sullo standard input e non vi siano
segnalazioni, l’applicazione dovra’ utilizzare non piu’ del 10% della capacita’
di lavoro della CPU.*/

#ifdef Posix_compile
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/sem.h>
#include <semaphore.h>
#include <fcntl.h>
#else
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <errno.h>

#define MAX_LEN 1024

char *filename;
int num_threads;
char **lines;
FILE *fp;

struct sembuf oper;
struct sembuf oper2;
int semid;
int semid2;
int ret;

void waitTurn(int semid, int turno) {
    oper.sem_num = turno;
    oper.sem_op = -1;
    oper.sem_flg = 0;

redo1:
    ret = semop(semid, &oper, 1);
    if(ret == -1 && errno == EINTR) {
        perror("semop waitTurn");
        exit(EXIT_FAILURE);
    }
    if(ret == -1) goto redo1;
}

void giveTurn(int semid, int turno) {
    oper.sem_num = turno;
    oper.sem_op = 1;
    oper.sem_flg = 0;

redo2:
    ret = semop(semid, &oper, 1);
    if(ret == -1 && errno == EINTR) {
        perror("semop giveTurn");
        exit(EXIT_FAILURE);
    }
    if(ret == -1) goto redo2;
}

void printer(int sig) {
    (void)sig;
    FILE *f = fopen(filename, "r");
    if (!f) {
        perror("fopen in printer");
        return;
    }
    char *lines_arr[10000]; // supponiamo max 10000 linee
    int count = 0;
    char line[MAX_LEN];
    while (fgets(line, sizeof(line), f)) {
        lines_arr[count] = strdup(line);
        count++;
    }
    fclose(f);

    printf("\n--- Linee immesse in ordine di arrivo ---\n");
    int batch;
    for (batch = 0; batch < count; batch += num_threads) {
        int end = batch + num_threads;
        if (end > count) end = count;
        // Stampa il gruppo in ordine inverso rispetto al file (cioè in ordine di arrivo)
        for (int i = end - 1; i >= batch; i--) {
            printf("%s", lines_arr[i]);
            free(lines_arr[i]);
        }
    }
    fflush(stdout);
}

void *worker(void *arg) {
    long me = (long)arg;
    long index = me;
    char buffer[MAX_LEN];
    while (1) {
        waitTurn(semid, index);
        if(fgets(buffer, sizeof(buffer), stdin) != NULL) {
            buffer[strcspn(buffer, "\n")] = '\0';

            if(feof(stdin)) break;

            printf("Thread %ld read line: %s\n", index, buffer);
            fflush(stdout);
        }else{
            if (feof(stdin)) break;
            if (ferror(stdin)) {
                perror("fgets error");
                exit(EXIT_FAILURE);
            }
            continue; // retry on error
        }
        if(index != num_threads - 1) {
            giveTurn(semid, (index + 1) % num_threads);
        }

        printf("index: %ld\n", index);

        waitTurn(semid2, index);

        printf("index: %ld\n", index);

        FILE *temp = fopen(filename, "a+");
        if (temp == NULL) {
            fprintf(stderr, "fopen error on %s: %s\n", filename, strerror(errno));
            exit(EXIT_FAILURE);
        }

        fwrite(buffer, 1, strlen(buffer), temp);
        fwrite("\n", 1, 1, temp);
        fflush(temp);
        fclose(temp);

        if(index != 0) {
            printf("index: %ld\n", index);
            giveTurn(semid2, (index - 1 + num_threads) % num_threads);
        }else if(index == 0) {
            // Reset semafori per il prossimo ciclo
            for (int i = 0; i < num_threads; i++) {
                semctl(semid, i, SETVAL, (i == 0) ? 1 : 0);
                semctl(semid2, i, SETVAL, (i == num_threads-1) ? 1 : 0);
            }
            giveTurn(semid, 0 % num_threads);
        }
        
    }

    return NULL;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s <numthreads> <filename>\n", argv[0]);
        return 1;
    }

    num_threads = atoi(argv[1]);
    filename = argv[2];

    fp = fopen(filename, "w+");
    if (fp == NULL) {
        fprintf(stderr, "fopen error on %s: %s\n", filename, strerror(errno));
        exit(EXIT_FAILURE);
    }

    semid = semget(IPC_PRIVATE, num_threads, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    semid2 = semget(IPC_PRIVATE, num_threads, IPC_CREAT | 0666);
    if (semid2 == -1) {
        perror("semget semid2");
        exit(EXIT_FAILURE);
    }

    for (int i = 0; i < num_threads; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < num_threads; i++) {
        if (semctl(semid2, i, SETVAL, (i == num_threads-1) ? 1 : 0) == -1) {
            perror("semctl semid2");
            exit(EXIT_FAILURE);
        }
    }

    pthread_t *tid = malloc(num_threads * sizeof *tid);
    if (!tid) {
        fprintf(stderr, "malloc error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    for (long i = 0; i < num_threads; i++) {
        if (pthread_create(&tid[i], NULL, worker, (void *)i) != 0) {
            perror("pthread_create error");
            exit(EXIT_FAILURE);
        }
    }

    signal(SIGINT, printer);

    while(1) pause();

    return 0;
}
