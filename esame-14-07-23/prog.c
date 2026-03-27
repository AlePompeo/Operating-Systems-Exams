/******************************************************************
 
SPECIFICATION TO BE IMPLEMENTED:
argomenti: filename, N thread, B byte
ogni thread legge B byte da stdin, quando tutti i thread hanno letto il
main process scrive i byte letti partendo da quelli letti dal Tn fino al T1 
sul file (filename). 
gestione sigint: contatore di sigint che va a stampare su stdout i byte
letti dal thread i-esimo (es: prima volta che ricevo sigint -> stampo 
i byte letti dal primo thread)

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

//posix version
//please compile with 'gcc prog-B-solution.c -DPosix_compile'

#define MAX_LINE 4096

struct sembuf oper;
int semid;

char* filename;
int B=0; //block size
int N=0; //number of threads
int ret;
char **buffers;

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

void signalHandler(int signo) {
    (void) signo;
    static int count_signal = 0;
    printf("\nSignal SIGINT received\n");
    printf("----------\n");
    if(count_signal < N){
        int len = buffers[count_signal] ? strlen(buffers[count_signal]) : 0;
        printf("Thread %d: %d bytes letti\n", count_signal+1, len);
        count_signal++;
    }
    else{
        printf("ho finito di stampare\n");
    }
}

void *worker(void *arg) {
    long me = (long)arg;
    errno = 0;

    signal(SIGINT, signalHandler);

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
        printf("%s\n", buffers[me]);

        if (me == N-1) {
            giveTurn(semid, N); // dopo che tutti i thread hanno letto, passa il turno al main
        } else {
            giveTurn(semid, (me+1) % N);
        }
    }

    return NULL;
}

int main(int argc, char** argv){
    if(argc!=4){
        printf("Usage: %s filename N_threads B_bytes\n",argv[0]);
        exit(EXIT_FAILURE);
    }

    filename = argv[1];
    N = atoi(argv[2]);
    B = atoi(argv[3]);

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

    buffers = (char**)malloc(sizeof(char*) * N);
    if(buffers == NULL){
        printf("errore malloc\n");
        exit(-1);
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

    signal(SIGINT, signalHandler); 

    while(1) {
        waitTurn(semid, N);
        printf("[Thread Main]: It's my turn to write\n");

		FILE *file = fopen(filename, "a");
		if(!file){
			printf("errore apertura file\n");
			exit(-1);
		}

		for(long i=N-1;i>=0;i--){
			//printf("ao\n");
			printf("stringhe: %s\n", buffers[i]);
			fprintf(file, "%s\n", buffers[i]);
			fflush(file);

		}
		fclose(file);

        giveTurn(semid, 0);
    }
    
	return 0;
}