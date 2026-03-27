/*
SPECIFICATION TO BE IMPLEMENTED:

Scrivere un programma che riceva in input tramite argv[] il nome di N file
con N >= 2, tutti diversi tra loro, che indicheremo per comodita' come
F1 ... FN.
I file F1 ... FN dovranno essere creati oppure troncati se esistenti.
Successivamente il main thread dell'applicazione dovra' attivare N threads,
che indicheremo per comodita' come T1 ... TN.
I threads dovranno indefinitamente leggere linee dallo standard input.
NON SEGUENDO ALCUNA REGOLA SPECIFICA che possa determinare il turno di lettura.
Quindi l'i-esima linea immessa sullo standard input potra' essere letta da uno
qualsiasi di tali threads.
Dopo la lettura della i-esima linea, il thread che ha effettuato tale lettura
dovra' scrivere la linea su uno dei file F1 ... FN, SECONDO UNA REGOLA CIRCOLARE.
Quindi la prima linea di input letta dovra' essere scritta su F1, la seconda
su F2 e cosi' via fino a FN, per poi ritornare a scrivere su F1.

L'applicazione dovra' gestire il segnale SIGINT (o CTRL C EVENT nel caso WinAPI)
in modo tale che quando il processo venga colpito esso dovra' riportare su standard
output l'esatta sequenza delle linee gia' lette e scritte sui file F1 ... FN,
rispettando nel riportare le linee l'esatto ordine con cui esse erano arrivate
originariamente tramite lo standard input.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni,
l'applicazione dovra' utilizzare non piu' del 10% della capacita' di lavoro della CPU.
*/

#ifdef Posix_compile
#define _GNU_SOURCE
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

#define MAX_LINE 4096
pthread_mutex_t stdin_mutex = PTHREAD_MUTEX_INITIALIZER; //start a tempo di compilazione
pthread_mutex_t atomic_buf_write = PTHREAD_MUTEX_INITIALIZER;

char **filenames;
long num_files;
int *files;
int order = 0;
char *lines[MAX_LINE] = {0}; //shared array

void printer(int sig) {
    (void)sig;

    FILE **fps = malloc(num_files * sizeof(FILE *));
    if (!fps) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    for (long i = 0; i < num_files; i++) {
        fps[i] = fopen(filenames[i], "r");
        if (!fps[i]) {
            fprintf(stderr, "fopen error on %s: %s\n", filenames[i], strerror(errno));
            exit(EXIT_FAILURE);
        }
    }

    printf("\n");
    long idx = 0;
    int lines_read = 0;
    char line[MAX_LINE];

    while (1) {
        int got_line = 0;
        for (long i = 0; i < num_files; i++) {
            if (fgets(line, sizeof(line), fps[idx]) != NULL) {
                line[strcspn(line, "\n")] = '\0';
                printf("%s\n", line);
                got_line = 1;
                lines_read++;
            }
            idx = (idx+1) % num_files;
        }
        if (!got_line) break;
    }

    for (long i = 0; i < num_files; i++) {
        fclose(fps[i]);
    }
    free(fps);
}

void *worker(void *arg) {
    long me = (long)arg;
    char buffer[MAX_LINE];

    sigset_t set;
    sigfillset(&set);
    sigprocmask(SIG_BLOCK, &set, NULL);

    while (1) {
        // Lettura atomica da stdin
        if(pthread_mutex_lock(&stdin_mutex)) {
            perror("pthread_mutex_lock stdin");
            exit(EXIT_FAILURE);
        }
        if (fgets(buffer, sizeof(buffer), stdin) != NULL) {

            buffer[strcspn(buffer, "\n")] = '\0';
            if (feof(stdin)) {
                break;
            }
            printf("[Thread %ld]: Read line: %s\n", me, buffer);
            printf("[Thread %ld]: Current order: %d\n", me, order);
            fflush(stdout);

            // Usa direttamente order come indice circolare
            int current_order = order;
            order = (order + 1) % num_files;

            // Salva la linea letta nell'array condiviso
            if (lines[current_order]) free(lines[current_order]);
            lines[current_order] = strdup(buffer);
            if (!lines[current_order]) {
                fprintf(stderr, "strdup error\n");
                exit(EXIT_FAILURE);
            }

            printf("[Thread %ld]: writing lines\n", me);
            if(lines[current_order] != NULL) {
                if(write(files[current_order], lines[current_order], strlen(lines[current_order])) == -1 || write(files[current_order], "\n", 1) == -1) {
                    fprintf(stderr, "write error on %s: %s\n", filenames[current_order], strerror(errno));
                    exit(EXIT_FAILURE);
                }
            }

        } else {
            pthread_mutex_unlock(&stdin_mutex);
            if (errno != 0) {
                fprintf(stderr, "fgets error: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
            }
            continue;
        }
        if(pthread_mutex_unlock(&stdin_mutex)) {
            perror("pthread_mutex_unlock stdin");
            exit(EXIT_FAILURE);
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if(argc < 2) {
        printf("Usage: %s file1 file2 [file3 ... fileN]\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    num_files = argc - 1;
    filenames = &argv[1];

    files = malloc(num_files * sizeof(int));
    if(files == NULL) {
        fprintf(stderr, "malloc error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    for(long j = 0; j < num_files; j++) {
        files[j] = open(filenames[j], O_RDWR | O_CREAT | O_TRUNC, 0644);
        if(files[j] == -1) {
            fprintf(stderr, "open error on %s: %s\n", filenames[j], strerror(errno));
            exit(EXIT_FAILURE);
        }   
    }

    pthread_t* tids = malloc(num_files * sizeof(pthread_t));
    if(tids == NULL) {
        fprintf(stderr, "malloc error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    for(long i = 0; i < num_files; i++) {
        if(pthread_create(&tids[i], NULL, worker, (void*)i) != 0) {
            fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
        }
    }

    signal(SIGINT,printer);

    while(1) pause();

    return 0;
}
