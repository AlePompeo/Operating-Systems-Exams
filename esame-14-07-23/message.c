/*SPECIFICATION TO BE IMPLEMENTED:
2023/07/14
argomenti: filename, N thread, B byte
ogni thread legge B byte da stdin, quando tutti i thread hanno letto il
main process scrive i byte letti partendo da quelli letti dal Tn fino al T1 
sul file (filename). 
gestione sigint: contatore di sigint che va a stampare su stdout i byte
letti dal thread i-esimo (es: prima volta che ricevo sigint -> stampo 
i byte letti dal primo thread)

//non usare funzioni come read, bensi fai un buffer[blocco] e poi usi fgets

*****************************************************************/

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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
//#define MAX 1024

long num_threads;
long blocco;
char *filename;
int sem_main;
int sem_thread;
int sem_write;
char **buffers;

int c;
long count;
long contatore;
long count_signal;

void handler(int signo){
	printf("\nè stata call una interruzione\n");
	printf("----------\n");
	if(count_signal < num_threads){
	printf("stampo : %s\n", buffers[count_signal]);
	count_signal++;
	}
	else{
		printf("ho finito di stampare\n");
	}
}



void *work(void *param){
	long me = (long)param;
	struct sembuf oper;
	int ret;
	while(1){
		oper.sem_num = me % num_threads;
		oper.sem_flg = 0;
		oper.sem_op = -1;
		ret = semop(sem_thread, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_thread nel work\n");
				exit(-1);
			}
		}
		count_signal = 0;
		printf("il thread %ld aspetta la stringa di lunghezza %ld\n", me, blocco);
		
		/*int n=0;
		while(1){
			char *ch;
			int n=0;
			while(n<blocco){

				ssize_t r = read(0, &ch, 1);
				if(r==0){

				}
				else if(r==-1){
					if(errno == EINTR){

					}
					else{
						perror("read\n");
						break;
					}
				}
				else{
					//r==1
					if(ch == "\n")
						continue;
					buffers[n++] = ch;
				}
			}
			buffers[n] = '\0';
		}
		printf("%s\n", (char*)buffers);*/

		// Ogni thread ha un suo buffer
buffers[me] = malloc(blocco + 1);
if(!buffers[me]) {
    perror("malloc");
    exit(1);
}

int n = 0;
char ch;

// Finché non abbiamo letto B caratteri
while(n < blocco) {

    ssize_t r = read(0, &ch, 1);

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


       

		
		



		/*c = read(0, line, b{locco);
		line[strcspn(line, "\n")] = '\0'; //rimuovo newline*/
		//buffers[me] = strdup(line);
		

		
		if(me != num_threads - 1){
			count++;

		oper.sem_num = (me+1) % num_threads;
		oper.sem_flg = 0;
		oper.sem_op = 1;
		ret = semop(sem_thread, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_thread finale nel work\n");
				exit(-1);
			}
		}
	}
	else{
		printf("i thread hanno finito di leggere\n");
		oper.sem_num = 0;
		oper.sem_flg = 0;
		oper.sem_op = 1;
		ret = semop(sem_main, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_main nel work\n");
				exit(-1);
			}
		}
	  }
	}
}

int main(int argc, char *argv[]){
	if(argc != 4){
		printf("errore devo avere 4 argc\n");
		exit(-1);
	}
	filename = argv[1];
	FILE *file;
	count = 0;
	count_signal = 0;
	file = fopen(filename, "w");
	if(file == NULL){
		printf("errore file\n");
		exit(-1);
	}
	//printf("creato file : %s\n", filename);
	num_threads = strtol(argv[2], NULL, 10);
	//printf("num_threads : %ld\n", num_threads);
	blocco = strtol(argv[3], NULL, 10);
	//printf("blocco : %ld\n", blocco);
	pthread_t tid;
	struct sembuf oper;
	buffers = (char**)malloc(sizeof(char*) * num_threads);
	if(buffers == NULL){
		printf("errore malloc\n");
		exit(-1);
	}

	sem_main = semget(IPC_PRIVATE, 1, IPC_CREAT | 0666);
	sem_write = semget(IPC_PRIVATE, 1, IPC_CREAT | 0666);
	sem_thread = semget(IPC_PRIVATE, num_threads, IPC_CREAT | 0666);
	if(sem_main < 0 || sem_thread < 0 || sem_write < 0){
		printf("errore semget\n");
		exit(-1);
	}
	int ret;

	ret = semctl(sem_write, 0, SETVAL, 1);
	if(ret < 0){
		printf("errore sem_write nel semctl\n");
		exit(-1);
	}


	ret = semctl(sem_main, 0, SETVAL, 0);
	if(ret < 0){
		printf("errore sem_main nel semctl\n");
		exit(-1);
	}
	for(int i=0;i<num_threads;i++){
		ret = semctl(sem_thread, i, SETVAL, (i==0) ? 1 : 0);
		if(ret < 0){
			printf("errore sem_thread nel semctl\n");
			exit(-1);
		}
	}
	for(long i=0;i<num_threads;i++){
		if(pthread_create(&tid, NULL, work, (void*)i) != 0){
			printf("errore gen thread\n");
			exit(-1);
		}
	}
	signal(SIGINT, handler);
	while(1){
		oper.sem_num = 0;
		oper.sem_flg = 0;
		oper.sem_op = -1;
		ret = semop(sem_main, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_main nel main\n");
				exit(-1);
			}
		}
		//FILE *file;

		//fopen operazione bloccante chiedere qui se cosi va bene

		/*oper.sem_num = 0;
		oper.sem_flg = 0;
		oper.sem_op = -1;
		ret = semop(sem_write, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_write nel main\n");
				exit(-1);
			}
		}*/


		file = fopen(filename, "a");
		if(file == NULL){
			printf("errore apertura file\n");
			exit(-1);
		}
		//printf("quanto vale count %ld\n", count);
		//printf("e questa stringa %s\n", buffers[0]);
		for(long i=count;i>=0;i--){
			//printf("ao\n");
			printf("stringhe: %s\n", buffers[i]);
			fprintf(file, "%s\n", buffers[i]);
			fflush(file);

		}
		fclose(file);

		/*oper.sem_num = 0;
		oper.sem_flg = 0;
		oper.sem_op = 1;
		ret = semop(sem_write, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_write nel main\n");
				exit(-1);
			}
		}*/



		count = 0;

		oper.sem_num = 0;
		oper.sem_flg = 0;
		oper.sem_op = 1;
		ret = semop(sem_thread, &oper, 1);
		if(ret < 0){
			if(errno == EINTR){
				continue;
			}
			else{
				printf("errore sem_thread nel main\n");
				exit(-1);
			}
		}
	}
}