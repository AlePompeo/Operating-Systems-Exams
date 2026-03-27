#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINE 4096

int B = 0; // block size
int N = 0; // number of threads

struct sembuf oper;
int semid;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

int ret;

char **buffers; // buffer per ogni thread

void waitTurn(int semid, int turno) {
    oper.sem_num = turno;
    oper.sem_op = -1;  // aspetta il turno
    oper.sem_flg = 0;

redo1:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
        printf("semop error (1)\n");
        exit(-1);
    }
    if (ret == -1) goto redo1;
}

void giveTurn(int semid, int nextTurno) {
    oper.sem_num = nextTurno;
    oper.sem_op = 1;  // assegna il turno al prossimo
    oper.sem_flg = 0;

redo2:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
        printf("semop error (2)\n");
        exit(-1);
    }
    if (ret == -1) goto redo2;
}

void signal_handler(int sig) {
    (void)sig;

    FILE **fps = malloc(N * sizeof(FILE *));
    if (!fps) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    printf("\n--- Ricostruzione sequenza di bytes ---\n");
    // Apri tutti i file in lettura
    for (int i = 0; i < N; i++) {
        char fname[64];
        snprintf(fname, sizeof(fname), "output_%d", i);
        fps[i] = fopen(fname, "r");
        if (!fps[i]) {
            fps[i] = NULL;
        }
    }

    int active = N;
    while (active > 0) {
        active = 0;
        for (int i = 0; i < N; i++) {
            if (fps[i]) {
                char buf[MAX_LINE];
                size_t r = fread(buf, 1, B, fps[i]);
                if (r > 0) {
                    fwrite(buf, 1, r, stdout);
                    active++;
                } else {
                    fclose(fps[i]);
                    fps[i] = NULL;
                }
            }
        }
    }
    free(fps);
    fflush(stdout);
}

void *worker(void *arg) {
    long me = (long)arg;

    while(1) {
        waitTurn(semid, me);
        printf("[Thread %ld]: It's my turn to read\n", me);

        // Ogni thread ha un suo buffer
        buffers[me] = malloc(B + 1);
        if(!buffers[me]) {
            perror("malloc");
            exit(1);
        }

        int n = 0;
        char ch;

        // Finché non abbiamo letto B caratteri
        while(n < B) {
            ssize_t r = read(STDIN_FILENO, &ch, 1);

            if(r == -1) {
                if(errno == EINTR) continue;   // Ritento
                perror("read");
                exit(1);
            }

            if(r == 0) {
                // EOF: non ci sono più caratteri ora
                // Aspettiamo che l’utente inserisca qualcosa
                continue;
            }

            if(ch == '\n') continue; // Non contare newline

            buffers[me][n++] = ch;  // Accumulo byte valido
        }

        // Chiudiamo la stringa
        buffers[me][n] = '\0';
        printf("[Thread %ld]: buffer = %s\n", me, buffers[me]);

        // Scrivi il buffer nel file di output
        char fname[64];
        snprintf(fname, sizeof(fname), "output_%ld", me);
        FILE *f = fopen(fname, "a");
        if (!f) {
            perror("fopen worker");
            exit(EXIT_FAILURE);
        }
        fwrite(buffers[me], 1, n, f);
        fclose(f);

        free(buffers[me]);
        giveTurn(semid, (me + 1) % N);
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if(argc != 3) {
        printf("Usage: %s <block size B> <number of threads N>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    B = atoi(argv[1]);
    N = atoi(argv[2]);
    if(B <= 0 || N <= 0) {
        fprintf(stderr, "Both B and N must be positive integers\n");
        exit(EXIT_FAILURE);
    }

    // N turni
    semid = semget(IPC_PRIVATE, N, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    // Inizializzazione
    for (int i = 0; i < N; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
    }

    buffers = malloc(N * sizeof(char*));
    if (!buffers) {
        perror("malloc buffers");
        exit(EXIT_FAILURE);
    }

    pthread_t* tids = malloc(N * sizeof(pthread_t));
    if(tids == NULL) {
        fprintf(stderr, "malloc error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    for(long i = 0; i < N; i++) {
        if(pthread_create(&tids[i], NULL, worker, (void*)i) != 0) {
            fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
        }
    }

    signal(SIGINT, signal_handler);

    while(1) pause();

    return 0;
}