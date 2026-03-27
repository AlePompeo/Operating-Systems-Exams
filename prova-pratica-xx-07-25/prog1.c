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

VERSIONE ITALIANA
Scrivere un programma che riceva in input tramite argv[] il nome di un file F e due
stringhe S1 e S2 diverse tra loro.
Il main thread dell'applicazione dovra' creare il file F oppure troncarlo se esistente.
Successivamente dovra' lanciare due nuovi thread T1 e T2, e successivamente leggere
stringhe in modo indefinito dallo standard input.
Per ogni stringa S letta dal main thread, i due thread T1 e T2 dovranno eseguire le 
seguenti attivita':
1) T1 dovra' controllare se la stringa S1 sia una sottostringa della stringa S;
2) in caso di controllo con esito positivo al punto precedente, il thread T2 dovra'
controllare se la stringa S2 sia una sottostringa della stringa S, 
ed in caso positivo dovra' inserire la stringa S su una nuova linea del file F. 

L'applicazione dovra' gestire il segnale  SIGINT (o CTRL_C_EVENT nel caso WinAPI) 
in modo tale che quando il processo venga colpito esso dovra' attivare un nuovo thread
che scandisca il contenuto di F per eliminare la prima linea dello stesso file (se esistente)
lasciando le altre linee del file nello stesso ordine con cui sono presenti.

In caso non vi sia immissione di dati sullo standard input e non vi siano segnalazioni, 
l'applicazione dovra' utilizzare non piu' del 10% della capacita' di lavoro della CPU.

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
char *buffer;
char S[MAX_LINE];

int fd;
char *filename;
char *s1;
char *s2;
int N;
int ret;

pthread_mutex_t stdin_mutex = PTHREAD_MUTEX_INITIALIZER; //start a tempo di compilazione
pthread_mutex_t atomic_buf_write = PTHREAD_MUTEX_INITIALIZER;

// Struttura per semop
#define NUM_TURNI 3 // 0: main, 1: T1, 2: T2
struct sembuf oper;
int semid;

volatile sig_atomic_t sigint_flag = 0;

void waitTurn(int semid, int turno) {
    oper.sem_num = turno;
    oper.sem_op = -1;
    oper.sem_flg = 0;

redo1:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
        printf("semop error (1)\n");
        exit(-1);
    }
    if (ret == -1 && errno == EINTR) goto redo1;
}

void giveTurn(int semid, int nextTurno) {
    oper.sem_num = nextTurno;
    oper.sem_op = 1; 
    oper.sem_flg = 0;

redo2:
    ret = semop(semid, &oper, 1);
    if (ret == -1 && errno != EINTR){
        printf("semop error (1)\n");
        exit(-1);
    }
    if (ret == -1 && errno == EINTR) goto redo2;
}

void *worker_printer(void *arg) {
    (void)arg;
    const char *temp_name = "tempfile.tmp";

    FILE *fp_in = fopen(filename, "r");
    if (!fp_in) {
        perror("fopen input");
        pthread_exit(NULL);
    }

    FILE *fp_temp = fopen(temp_name, "w+");
    if (!fp_temp) {
        perror("fopen temp");
        fclose(fp_in);
        pthread_exit(NULL);
    }

    char buffer_local[MAX_LINE];
    int line = 0;

    while (fgets(buffer_local, sizeof(buffer_local), fp_in)) {
        line++;
        if (line > 1) {
            fwrite(buffer_local, sizeof(char), strlen(buffer_local), fp_temp);
        }
    }

redo_seek:
    if(fseek(fp_temp, 0, SEEK_SET) != 0) {
        if(errno == EINTR) goto redo_seek;
        perror("fseek");
        fclose(fp_in);
        fclose(fp_temp);
        remove(temp_name);
        pthread_exit(NULL);
    }

    FILE *fp_out = fopen(filename, "w");
    if (!fp_out) {
        perror("fopen output");
        fclose(fp_in);
        fclose(fp_temp);
        remove(temp_name);
        pthread_exit(NULL);
    }

    while (fgets(buffer_local, sizeof(buffer_local), fp_temp)) {
        fwrite(buffer_local, sizeof(char), strlen(buffer_local), fp_out);
    }

    fclose(fp_in);
    fclose(fp_temp);
    fclose(fp_out);
    remove(temp_name);

    return NULL;
}

void handler(int sig) {
    (void)sig;
    sigint_flag = 1;
}

void *worker(void *arg) {
    long me = (long)arg;

    sigset_t set;
    sigfillset(&set);
    sigprocmask(SIG_BLOCK, &set, NULL);

    printf("[Thread %ld]: started\n", me);
    fflush(stdout);

    while(1) {
        if(me == 0) {
            waitTurn(semid, 1);
            printf("[Thread %ld]: turn 1\n", me);

            printf("[Thread %ld]: buffer: %s\n", me, buffer);
            fflush(stdout);

            if (strstr(buffer, s1) != NULL) {
                printf("[Thread %ld]: s1 found in line: %s\n", me, buffer);
                fflush(stdout);

                giveTurn(semid, 2); //a t2
            } else {
                giveTurn(semid, 0); //a main
            }
        }

        if(me == 1) {
            waitTurn(semid, 2);
            printf("[Thread %ld]: turn 2\n", me);

            printf("[Thread %ld]: buffer: %s\n", me, buffer);
            fflush(stdout);

            if (strstr(buffer, s2) != NULL) {
                printf("[Thread %ld]: s2 found in line: %s\n", me, buffer);
                fflush(stdout);

                if (fd == -1) {
                    fprintf(stderr, "file not opened\n");
                    exit(EXIT_FAILURE);
                }
redo_1:
                if(pthread_mutex_lock(&atomic_buf_write)) {
                    if (errno == EINTR) goto redo_1;
                    printf("main thread - mutex lock attempt error\n");
                    exit(EXIT_FAILURE);
                }
                write(fd, buffer, strlen(buffer));
                write(fd, "\n", 1);
redo_2:
                if(pthread_mutex_unlock(&atomic_buf_write)) {
                    if (errno == EINTR) goto redo_2;
                    printf("main thread - mutex unlock attempt error\n");
                    exit(EXIT_FAILURE);
                }

                printf("[Thread %ld]: Written line to file: %s\n", me, buffer);
                fflush(stdout);
            }
            giveTurn(semid, 0); //a main
        }
    }
    return NULL;
}

int main(int argc, char** argv) {
    if (argc != 4) {
        printf("Usage: %s filename S1 S2\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    filename = argv[1];
    s1 = argv[2];
    s2 = argv[3];
    N = argc-1;
    printf("Filename: %s, S1: %s, S2: %s\n", filename, s1, s2);
    fflush(stdout);

    buffer = malloc(MAX_LINE);
    if (buffer == NULL) {
        fprintf(stderr, "malloc error: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    memset(buffer, 0, MAX_LINE);

    fd = open(filename, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if(fd == -1) {
        fprintf(stderr, "open error on %s: %s\n", argv[1], strerror(errno));
        exit(EXIT_FAILURE);
    }

    //3 turni
    semid = semget(IPC_PRIVATE, NUM_TURNI, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < NUM_TURNI; i++) {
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

    for(long i = 0; i < N-1; i++) {
        printf("Creating thread %ld\n", i);
        fflush(stdout);
        if (pthread_create(&tids[i], NULL, worker, (void*)i) != 0) {
            fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
            exit(EXIT_FAILURE);
        }
    }

    /* INSTALLAZIONE DEL GESTORE DI SEGNALE: usiamo sigaction senza SA_RESTART
       in modo che le chiamate bloccanti come scanf vengano interrotte e il main
       possa reagire immediatamente al segnale. */
    struct sigaction sa;
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* no SA_RESTART --> syscall vengono interrotte */
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        exit(EXIT_FAILURE);
    }

    errno = 0;
    while(1) {
        waitTurn(semid, 0);
        printf("[Thread Main]: turn 0\n");

read_again:
        ret = scanf("%4095s", buffer);

        if (ret == EOF) {
            if (feof(stdin)) {
                break;
            }
            if (errno == EINTR) {
                if (sigint_flag) {
                    pthread_t tid;
                    if (pthread_create(&tid, NULL, worker_printer, NULL) != 0) {
                        fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
                    } else {
                        pthread_detach(tid);
                    }
                    sigint_flag = 0;
                }

                clearerr(stdin);
                goto read_again;
            } else {
                perror("scanf");
                break;
            }
        } else if (ret == 1) {
            printf("[Thread Main]: Read word: %s\n", buffer);
            fflush(stdout);

            if (sigint_flag) {
                pthread_t tid;
                if (pthread_create(&tid, NULL, worker_printer, NULL) != 0) {
                    fprintf(stderr, "pthread_create error: %s\n", strerror(errno));
                } else {
                    pthread_detach(tid);
                }
                sigint_flag = 0;
            }

            giveTurn(semid, 1); //a t1
        } else {
            clearerr(stdin);
            goto read_again;
        }
    }

    return 0;
}
