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
Scrivere un programma che riceva in input tramite argv[1] e argv[2] seguenti 
due parametri:
- in argv[1] la taglia del blocco B
- in argv[2] il numero di thread N.
L'applicazione dovra' quindi generare N tread, che indicheremo con T1 ... TN.
Ciascuno di questi thread dovra', secondo una turnazione circolare, acquisire 
un blocco di B bytes dallo standard input e dovra' scriverli in un file il cui 
nome dovra' essere "output_<THREAD_ID>".
Questo file dovra' essere creato dallo stesso thread in carico di gestirlo, in 
particolare al suo stesso startup.
Il main thread, dopo aver creato gli N thread che effettueranno le operazioni sopra
indicate, rimarra' in pausa.

L'applicazione dovra' gestire il segnale  SIGINT (o CTRL_C_EVENT nel caso WinAPI) 
in modo tale che quando il processo venga colpito il suo main thread dovra' 
riportare su standard output il contenuto dei file aggiornati dagli N thread
in modo che sia ricostruita esattamente la stessa sequenza di bytes originariamente 
acquisita tramite standard input.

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

int B = 0; // block size
int N = 0; // number of threads

struct sembuf oper;
int semid;
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

int ret;

char filename[MAX_LINE];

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
		printf("semop error (1)\n");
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

    printf("\n");
    long idx = 0;
    int lines_read = 0;
    char line[MAX_LINE];

    while (1) {
        int got_line = 0;
        for (long i = 0; i < N; i++) {
            pthread_mutex_lock(&mutex);
            char filename[64];
            snprintf(filename, sizeof(filename), "output_%d", i);
            fps[i] = fopen(filename, "r");
            if (!fps[i]) {
                continue;
            }

            if (fgets(line, sizeof(line), fps[idx]) != NULL) {
                line[strcspn(line, "\n")] = '\0';
                printf("%s\n", line);
                got_line = 1;
                lines_read++;
            }
            idx = (idx+1) % N;
            pthread_mutex_unlock(&mutex);
        }
        if (!got_line) break;
    }

    for (long i = 0; i < N; i++) {
        fclose(fps[i]);
    }
    free(fps);
}

void *worker(void *arg) {
    long me = (long)arg;

    while(1) {
        waitTurn(semid, me);
        printf("[Thread %ld]: It's my turn to read\n", me);

        char *buffer = malloc((B + 1) * sizeof(char));
        if (!buffer) {
            fprintf(stderr, "malloc error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
        }

        ssize_t bytes_read;
redo_read:
        bytes_read = fread(buffer, sizeof(char), B, stdin);
        if (bytes_read < 0) {
            if (errno == EINTR) goto redo_read;
            fprintf(stderr, "fread error: %s\n", strerror(errno));
            free(buffer);
            exit(EXIT_FAILURE);
        } else if (bytes_read == 0) {
            free(buffer);
            continue; // no data read, try again
        }

        buffer[bytes_read] = '\0'; // null-terminate the string

        //create output file
        snprintf(filename, sizeof(filename), "output_%ld", me);
        FILE *f = fopen(filename, "a+");
        if (!f) {
            perror("fopen worker");
            exit(EXIT_FAILURE);
        }

        size_t written;
redo_write:
        written = fwrite(buffer, sizeof(char), bytes_read, f);
        if (written < (size_t)bytes_read) {
            if (errno == EINTR) goto redo_write;
            fprintf(stderr, "fwrite error: %s\n", strerror(errno));
            free(buffer);
            fclose(f);
            exit(EXIT_FAILURE);
        }

        free(buffer);
        fflush(f); // ensure data is written to disk
        fclose(f);
        giveTurn(semid, (me + 1) % N);
    }
    return NULL;

}

int main(int argc, char *argv[]) {
    if(argc != 3) {
        printf("Usage: %s taglia B, numero threads N]\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    B = atoi(argv[1]);
    N = atoi(argv[2]);
    if(B <= 0 || N <= 0) {
        fprintf(stderr, "Both B and N must be positive integers\n");
        exit(EXIT_FAILURE);
    }

	//N turni
    semid = semget(IPC_PRIVATE, N, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    //Inizializzazione
    for (int i = 0; i < N; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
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