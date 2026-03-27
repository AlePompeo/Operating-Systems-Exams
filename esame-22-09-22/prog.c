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
Implementare una programma che riceva in input, tramite argv[], 
N differenti stringhe S1 ... SN, con N maggiore o uguale a 1.
Per ognuna delle stringhe dovra' essere attivato un nuovo processo  
che gestira' tale stringa  (indichiamo quindi con P1 ... PN i 
processi che dovranno essere attivati).
Il processo originale dovra' leggere stringhe dallo standard input, e dovra'
comunicare ogni stringa letta a P1. P1 dovra' verificare se la stringa ricevuta
e' uguale alla stringa S1 da lui gestita, e dovra' incrementare un contatore
in caso positivo. Altrimenti, in caso negativo, dovra' comunicare la stringa
ricevuta al processo P2 che fara' lo stesso controllo, e cosi' via fino a PN.

L'applicazione dovra' gestire il segnale SIGINT (o CTRL_C_EVENT nel caso
WinAPI) in modo tale che quando uno qualsiasi dei processi Pi venga colpito
esso dovra' riportare su standard output il valore del contatore che indica
quante volte la stringa Si e' stata trovata uguale alla stringa che 
il processo originale aveva letto da standard input. Il processo originale 
non dovra' invece eseguire alcuna attivita' all'arrivo della segnalazione.

In caso non vi sia immissione di dati sullo standard input, e non vi siano 
segnalazioni, l'applicazione dovra' utilizzare non piu' del 5% della capacita' 
di lavoro della CPU.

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

#define MAX_STR 256
#define MAX_PROC 50

struct sembuf oper;
int semid;
int ret;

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

volatile sig_atomic_t sigint_flag = 0;

void sigint_handler(int sig) {
    (void)sig;
    sigint_flag = 1;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s S1 [S2 ... SN]\n", argv[0]);
        exit(EXIT_FAILURE);
    }
    int N = argc - 1;
    if (N > MAX_PROC) {
        fprintf(stderr, "Troppi processi!\n");
        exit(EXIT_FAILURE);
    }

    //N turni
    semid = semget(IPC_PRIVATE, N+1, IPC_CREAT | 0666);
    if (semid == -1) {
        perror("semget");
        exit(EXIT_FAILURE);
    }

    //Inizializzazione
    for (int i = 0; i < N+1; i++) {
        if (semctl(semid, i, SETVAL, (i == 0) ? 1 : 0) == -1) {
            perror("semctl");
            exit(EXIT_FAILURE);
        }
    }

    char **strings = argv + 1;
    int pipes[MAX_PROC][2];

    // Crea N pipe
    for (int i = 0; i < N; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            exit(EXIT_FAILURE);
        }
    }

    signal(SIGINT, sigint_handler);

    // Crea N processi
    for (int i = 0; i < N; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            exit(EXIT_FAILURE);
        }
        if (pid == 0) {

            /* Chiudi pipe inutili
            for (int k = 0; k < N; k++) {
                if (k != i) close(pipes[k][0]);
                if (k != i-1) close(pipes[k][1]);
            }
            */
            int count = 0;
            char buf[MAX_STR];
            long me = i;
            ssize_t r;
            me++;

            while (1) {
                waitTurn(semid, me);

                if (sigint_flag) {
                    printf("[Processo %d gestisce '%s'] Contatore: %d\n", i+1, strings[i], count);
                    fflush(stdout);
                    sigint_flag = 0;
                    giveTurn(semid, 0);
                }

                printf("Process %ld it's my turn\n", me);
                if(me == 1) {
                    // Primo processo legge dalla pipe 0
        redo_read1:
                    r = read(pipes[0][0], buf, sizeof(buf)-1);
                    if (r <= 0 && errno == EINTR) goto redo_read1;
                    buf[r] = 0;
                    printf("Process %d read %zd bytes\n", i+1, r);
                } else {
        redo_read2:
                    printf("Process %d waiting to read from Process %d\n", i+1, i);
                    r = read(pipes[i][0], buf, sizeof(buf)-1);
                    if (r <= 0 && errno == EINTR) goto redo_read2;
                    buf[r] = 0;
                    printf("Process %d read %zd bytes\n", i+1, r);
                }

                if (strcmp(buf, strings[i]) == 0) {
                    count++;
                    printf("Process %d found match for '%s' (count=%d)\n", i+1, strings[i], count);
                    giveTurn(semid, 0);
                    continue;
                } else if (strcmp(buf, strings[i]) != 0) {
                    printf("Process %d forwarding string '%s' to Process %d\n", i+1, buf, i+2);
//redo_write:
                    write(pipes[i+1][1], buf, strlen(buf));
                    printf("buffer forwarded: %s\n", buf);
                    //if (w == -1 && errno != EINTR) goto redo_write;
                    printf("Process %d forwarded string to Process %d\n", i+1, i+2);
                    giveTurn(semid, me+1);
                }
            }
            exit(0);
        }
    }

    for (int i = 1; i < N; i++) close(pipes[i][0]);
    for (int i = 1; i < N; i++) close(pipes[i][1]);
    close(pipes[0][0]);

    char line[MAX_STR];
    ssize_t w;
    while (fgets(line, sizeof(line), stdin)) {
        waitTurn(semid, 0);
        line[strcspn(line, "\n")] = 0;
redo_write1:
        w = write(pipes[0][1], line, strlen(line));
        if (w == -1 && errno != EINTR) goto redo_write1;
        printf("Main process sent string: %s\n", line);
        giveTurn(semid, 1);
    }

    // Cleanup
    for (int i = 0; i < N; i++) {
        close(pipes[i][1]);
    }
    return 0;
}