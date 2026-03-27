/*
Scrivere un programma che riceva in input tramite argv[] i nomi di N diversi
file che indicheremo per semplicita' come F1, F2 ... FN.
I file dovranno essere creati (o troncati se esistenti) al lancio dell'applicazione.
Il main thread dell'applicazione dovra' leggere linee dallo standard input in modo
indefinito. Per ogni linea letta, dovranno essere identificate (se esistenti)
le prime N stringhe presenti su di essa, e per ognuna di queste stringhe,
per esempio la stringa i-esima, dovra' essere attivato un nuovo thread che dovra'
scrivere tale stringa su una nuova linea del file Fi. Al termine di tale scrittura
il thread dovra' semplicemente terminare. Nel caso in cui su una linea letta dal main
thread ci siano M < N stringhe, la stringa da inserire sui file FM+1 ... FN, sempre
tramite attivazione di un nuovo thread che faccia tale inserimento, dovra essere
la stringa "NONE". 

L'applicazione dovra' gestire il segnale SIGINT (o CTRL C EVENT nel caso WinAPI)
in modo tale che quando il processo venga colpito esso dovra' riportare su standard
output l'esatta sequenza delle linee gia' lette e scritte sui file F1 ... FN,
rispettando nel riportare le linee l'esatto ordine con cui esse erano arrivate
originariamente tramite lo standard input.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni,
l'applicazione dovra' utilizzare non piu' del 10% della capacita' di lavoro della CPU.*/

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

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>

#define MAX_LINE 4096

#define MAX_LINES 10000
static char *written_lines[MAX_LINES];
static long written_count = 0;
pthread_mutex_t lines_mutex = PTHREAD_MUTEX_INITIALIZER; //start a tempo di compilazione

char **filenames;
long num_files;
static FILE **files;        // array di FILE* aperti in append
pthread_mutex_t stdin_mutex = PTHREAD_MUTEX_INITIALIZER; //start a tempo di compilazione
int thread_count = 0;   

void sigint_handler(int sig) {
    pthread_mutex_lock(&lines_mutex);
    printf("\n--- Linee già scritte sui file ---\n");
    for (long i = 0; i < written_count; i++) {
        printf("%s\n", written_lines[i]);
    }
    pthread_mutex_unlock(&lines_mutex);
    fflush(stdout);
}

void *worker(void *arg) {
    char *text = (char *)arg;
    int ret;

redo_1:
    if(pthread_mutex_lock(&stdin_mutex)) {
        if (errno == EINTR) goto redo_1; //controllo per chiamata potenzialmente bloccante ma ridondante
        printf("main thread - mutex lock attempt error\n");
        exit(EXIT_FAILURE);
    }

rewrite:
    ret = fprintf(files[thread_count], "%s\n", text);
    if(ret == -1 && errno == EINTR) goto rewrite;
    fflush(files[thread_count]);

    printf("[Thread %ld]: Wrote '%s' to %s\n", pthread_self(), text, filenames[thread_count]);
    fflush(stdout);

    thread_count++;

redo_2:
    if(pthread_mutex_unlock(&stdin_mutex)) {
        if (errno == EINTR) goto redo_2; //controllo per chiamata potenzialmente bloccante ma ridondante
        printf("main thread - mutex unlock attempt error\n");
        exit(EXIT_FAILURE);
    }
    free(text);

    if (thread_count >= num_files) {
        thread_count = 0; // reset for next batch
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
    int ret;

	// apri tutti i file in append (crea o tronca)
    files = malloc(num_files * sizeof(FILE*));
    if (!files) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < num_files; i++) {
        files[i] = fopen(filenames[i], "w+");
        if (!files[i]) {
            perror("fopen");
            exit(EXIT_FAILURE);
        }
    }

    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);

    char buffer[MAX_LINE];
    while (1) {
        // Lettura atomica da stdin
redo_main_1:
        if(pthread_mutex_lock(&stdin_mutex)) {
            if (errno == EINTR) goto redo_main_1; //controllo per chiamata potenzialmente bloccante
            printf("main thread - mutex lock attempt error\n");
            exit(EXIT_FAILURE);
        }
        if (fgets(buffer, sizeof(buffer), stdin) != NULL) {

            buffer[strcspn(buffer, "\n")] = '\0';
            if (feof(stdin)) {
                break;
            }
            printf("[Thread Main]: Read line: %s\n", buffer);
            fflush(stdout);

            if (written_count < MAX_LINES) {
                written_lines[written_count++] = strdup(buffer);
            }

redo_main_2:
            if(pthread_mutex_unlock(&stdin_mutex)) {
                if (errno == EINTR) goto redo_main_2; //controllo per chiamata potenzialmente bloccante ma ridondante
                printf("main thread - mutex unlock attempt error\n");
                exit(EXIT_FAILURE);
            }

            // individua prime N stringhe
            char *tokens[num_files];
            int token_count = 0;
            char *saveptr = NULL;
            char *token = strtok_r(buffer, " \t\r\n", &saveptr);
            while (token != NULL && token_count < num_files) {
                tokens[token_count++] = token;
                token = strtok_r(NULL, " \t\r\n", &saveptr);
            }
            // se meno di N stringhe, riempi con "NONE"
            for(int i = token_count; i < num_files; i++) {
                tokens[token_count++] = "NONE";
            }

            // crea un thread per ogni stringa individuata
            for(long i = 0; i < token_count; i++) {
                char *t = strdup(tokens[i]);
                if (t == NULL) {
                    fprintf(stderr, "strdup error: %s\n", strerror(errno));
                    exit(EXIT_FAILURE);
                }
                pthread_t tid;
                ret = pthread_create(&tid, NULL, worker, (void *)t);
                if (ret != 0) {
                    fprintf(stderr, "pthread_create error: %s\n", strerror(ret));
                    exit(EXIT_FAILURE);
                }
                pthread_detach(tid);
            }

        } else {
redo_main_3:
            if(pthread_mutex_unlock(&stdin_mutex)) {
                if (errno == EINTR) goto redo_main_3; //controllo per chiamata potenzialmente bloccante ma ridondante
                printf("main thread - mutex unlock attempt error\n");
                exit(EXIT_FAILURE);
            }
            if (errno != 0) {
                fprintf(stderr, "fgets error: %s\n", strerror(errno));
                exit(EXIT_FAILURE);
            }
            continue;
        }
    }

    return 0;
}