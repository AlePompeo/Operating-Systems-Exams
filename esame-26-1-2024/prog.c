/******************************************************************
Welcome to the Operating System examination

You are editing the '/home/esame/prog.c' file. You cannot remove 
this file, just edit it so as to produce your own program according to
the specification listed below.

In the '/home/esame/'directory you can find a Makefile that you can 
use to compile this program to generate an executable named 'prog' 
in the same directory. Typing 'make posix' you will compile for 
Posix, while typing 'make winapi' you will compile for WinAPI just 
depending on the specific technology you selected to implement the
given specification. Most of the required header files (for either 
Posix or WinAPI compilation) are already included in the head of the
prog.c file you are editing. 

At the end of the examination, the last saved snapshot of this file
will be automatically stored by the system and will be then considered
for the evaluation of your exam. Modifications made to prog.c which are
not saved by you via the editor will not appear in the stored version
of the prog.c file. 
In other words, unsaved changes will not be tracked, so please save 
this file when you think you have finished software development.
You can also modify the Makefile if requesed, since this file will also
be automatically stored together with your program and will be part
of the final data to be evaluated for your exam.

PLEASE BE CAREFUL THAT THE LAST SAVED VERSION OF THE prog.c FILE (and of
the Makfile) WILL BE AUTOMATICALLY STORED WHEN YOU CLOSE YOUR EXAMINATION 
VIA THE CLOSURE CODE YOU RECEIVED, OR WHEN THE TIME YOU HAVE BEEN GRANTED
TO DEVELOP YOUR PROGRAM EXPIRES. 


SPECIFICATION TO BE IMPLEMENTED:
Scrivere un programma che riceva in input tramite argv[] un insime di N
stringhe, con N maggiore o uguale ad 1, che indicheremo con S1 ... SN.
Il main thread del programma dovra' leggere indefinitamente stringhe dallo standard input
e per ogni nuova stringa letta S dovra' attivare un nuovo thread, che riferiamo come T, 
passando a questo nuovo thread la stringa S letta come parametro.
Questo thread T dovra' controllare se la stringa S sia uguale a ciascuna
delle N stringhe S1 ... SN originariamente ricevute in input dal programma. Per ogni 
stringa trovata uguale all'atto del controllo, dovra' essere incrementato un contatore
apposito (si presuppne quindi che il programma gestisca N di questi contatori, uno per 
ognuna delle stringhe S1 ... SN ricevute tramite argv[]).

L'applicazione dovra' gestire il segnale  SIGINT (o CTRL_C_EVENT nel caso WinAPI) 
in modo tale che quando il processo venga colpito il suo main thread dovra' 
riportare su standard output il valore degli N contatori, su linee diverse dello 
stream di output, associando nel messaggio di output ciascuno dei valori alla relativa 
stringa S1 ... SN. La stessa informazione dovra' essere scritta all'interno di un file 
dal nome "output.txt" in modo che questo contenga sempre e solo i valori dei contatori 
piu' aggionati all'atto del processamento del segnale ricevuto.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni, 
l'applicazione dovra' utilizzare non piu' del 5% della capacita' di lavoro della CPU.

*****************************************************************/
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

#define MAX_LINE 4096

int N;
char **strings;
char buffer[MAX_LINE];
int *counters; // array di contatori atomici

pthread_mutex_t cnt_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t print_mutex = PTHREAD_MUTEX_INITIALIZER;

void printer(int sig) {
    (void)sig;
    pthread_mutex_lock(&print_mutex);
    FILE *f = fopen("output.txt", "w");
    if (!f) {
        perror("fopen output.txt");
        return;
    }

    for (int i = 0; i < N; i++) {
        printf("String: %s, Count: %d\n", strings[i], counters[i]);
        fprintf(f, "String: %s, Count: %d\n", strings[i], counters[i]);
    }

    fclose(f);
    pthread_mutex_unlock(&print_mutex);
}

void *worker(void *arg) {
    char *s = (char *)arg;
    printf("[Thread Worker]: Checking string: %s\n", s);
    fflush(stdout);

    pthread_mutex_lock(&cnt_mutex);
    // esegui il contatore per ogni stringa s1 sN
    for(int i = 0; i < N; i++) {
        if(strcmp(s, strings[i]) == 0) {
            counters[i]++;
            printf("[Thread Worker]: String matched: %s\n", s);
            fflush(stdout);
        }
    }
    pthread_mutex_unlock(&cnt_mutex);

    return NULL;
}

int main(int argc, char** argv){
    if(argc <= 1) {
        printf("Usage: %s S1 S2 ... SN\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    N = argc-1;
    strings = &argv[1];

    // Alloca e inizializza i contatori con malloc
    counters = malloc(N * sizeof(int));
    if (!counters) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < N; i++) {
        counters[i] = 0;
    }

    signal(SIGINT, printer);

    while(1) {
        if (fgets(buffer, sizeof(buffer), stdin) != NULL) {

            buffer[strcspn(buffer, "\n")] = '\0';
            if (feof(stdin)) {
                break;
            }
            printf("[Thread Main]: Read line: %s\n", buffer);
            fflush(stdout);

            /* create a heap copy of buffer and pass it to the worker thread */
            char *arg = strdup(buffer);
            if (arg == NULL) {
                fprintf(stderr, "strdup error: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
            }

            pthread_t tid;
            if (pthread_create(&tid, NULL, worker, (void*)arg) != 0) {
                fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
                free(arg);
                exit(EXIT_FAILURE);
            }
            /* detach so we don't need to join; worker should free the arg when done */
            if (pthread_detach(tid) != 0) {
                fprintf(stderr, "pthread_detach error: %s\n", strerror(errno));
            }

        } else {
            if (errno != 0) {
                fprintf(stderr, "fgets error: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
            }
            continue;
        }
    }

    return 0;
}
